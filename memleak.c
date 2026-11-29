// SPDX-License-Identifier: (LGPL-2.1 OR BSD-2-Clause)
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <limits.h>
#include <link.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <bpf/bpf.h>
#include <bpf/libbpf.h>

#include "memleak.h"
#include "memleak.skel.h"

struct config {
	const char *libc_path;
	int interval;
	unsigned int max_allocs;
	const char *pid_list;
	const char *name_list;
	const char *btf_path;
	const char *output_dir;
};

/*
 * CSV 输出目录可配置，默认 /var。每个文件以创建时刻命名：
 *   <dir>/memleak-stats-YYYYMMDD-HHMMSS.log
 * 每 MEMLEAK_ROTATE_SEC 秒关闭当前文件并新建一个带时间戳的文件，
 * 避免单一文件无限增长，也无需固定入口文件。
 */
#define MEMLEAK_CSV_BASENAME	"memleak-stats"
#define MEMLEAK_DEFAULT_OUTPUT_DIR	"/var"
#define MEMLEAK_ROTATE_SEC	(12 * 60 * 60)

/*
 * 一次快照中某个进程的可读视图：把 BPF PERCPU 统计聚合为单行输出所需的数据。
 * stat 中的 comm 与各计数器已经在 sum_stat() 中跨 CPU 合并。
 */
struct proc_view {
	unsigned int pid;
	struct memleak_stat stat;
	int leak;
};

/*
 * 用户态泄漏趋势跟踪状态：保存上一次快照的存活值、连续增长次数和最近出现序号。
 * growth 达到阈值时，print_snapshot() 在该进程行输出 LEAK? 提示。
 * last_seen 同时用于 find_state() 在表满时挑选最久未出现的槽位复用。
 */
struct leak_state {
	unsigned int pid;
	unsigned long long live_bytes;
	unsigned long long live_allocs;
	unsigned long long last_seen;
	int growth;
};

/*
 * CSV 写入器状态：持有打开的文件流与拼接后的完整路径，disabled 表示文件输出
 * 已被禁用（路径无效或发生写入错误），此后只保留 stdout 输出，不再重试。
 */
struct csv_writer {
	FILE *fp;
	char path[PATH_MAX];
	char dir[PATH_MAX];
	time_t opened_at;
	int disabled;
};

static volatile sig_atomic_t stopping;

/*
 * SIGINT/SIGTERM 信号处理：只设置全局停止标志，不在此做复杂清理。
 * 这样保持信号处理函数异步安全；主循环看到 stopping 后会退出，
 * 再统一执行 skeleton 销毁与内存释放。sig 参数本身不参与处理。
 */
static void on_signal(int sig)
{
	(void)sig;
	stopping = 1;
}

/*
 * 打印命令行帮助：列出所有过滤/间隔/容量/BTF/libc 参数，
 * 同时说明运行所需权限与泄漏标记规则，便于在现场直接查阅。
 */
static void usage(const char *prog)
{
	printf("Usage: %s [options]\n"
	       "\n"
	       "Batch userspace allocator call statistics and leak hints.\n"
	       "\n"
	       "Options:\n"
	       "  -p, --pid <pid[,pid...]>     only observe these PIDs\n"
	       "  -n, --name <name[,name...]>  only observe processes with these comm names\n"
	       "  -i, --interval <seconds>     snapshot interval (default: 2)\n"
	       "  -m, --max-allocs <number>    max tracked live allocations (default: 65536)\n"
	       "  -l, --libc <path>            libc binary to uprobe (auto-detected by default)\n"
	       "  -b, --btf <path>             custom BTF file when kernel BTF is unavailable\n"
	       "  -o, --output-dir <dir>       CSV output directory (default: /var)\n"
	       "  -h, --help                   show this help\n"
	       "\n"
	       "Each snapshot is appended as CSV to <dir>/memleak-stats-YYYYMMDD-HHMMSS.log\n"
	       "(default dir: /var); a new timestamped file is started every 12h,\n"
	       "so no single file grows forever and there is no fixed entry file.\n"
	       "Unwritable output directories only produce a warning; stdout is unaffected.\n"
	       "\n"
	       "Requires root or CAP_BPF/CAP_PERFMON plus uprobe access.\n"
	       "Live memory growth across three consecutive snapshots is flagged as a leak hint.\n",
	       prog);
}

/*
 * 解析并校验命令行参数。
 * 返回值约定：0 表示继续运行；1 表示已打印帮助，正常退出；-1 表示参数非法。
 * 对 --interval 和 --max-allocs 做范围检查，避免 0 间隔导致忙循环，
 * 或过大的 map 容量在嵌入式设备上分配失败。
 */
static int parse_args(int argc, char **argv, struct config *cfg)
{
	static const struct option long_opts[] = {
		{ "pid", required_argument, NULL, 'p' },
		{ "name", required_argument, NULL, 'n' },
		{ "interval", required_argument, NULL, 'i' },
		{ "max-allocs", required_argument, NULL, 'm' },
		{ "libc", required_argument, NULL, 'l' },
		{ "btf", required_argument, NULL, 'b' },
		{ "output-dir", required_argument, NULL, 'o' },
		{ "help", no_argument, NULL, 'h' },
		{ NULL, 0, NULL, 0 },
	};
	int opt;

	memset(cfg, 0, sizeof(*cfg));
	cfg->interval = 2;
	cfg->max_allocs = 65536;
	cfg->output_dir = MEMLEAK_DEFAULT_OUTPUT_DIR;

	while ((opt = getopt_long(argc, argv, "p:n:i:m:l:b:o:h", long_opts,
				  NULL)) != -1) {
		char *end = NULL;
		long value;

		switch (opt) {
		case 'p':
			cfg->pid_list = optarg;
			break;
		case 'n':
			cfg->name_list = optarg;
			break;
		case 'i':
			value = strtol(optarg, &end, 10);
			if (*optarg == '\0' || !end || *end != '\0' ||
			    value < 1 || value > 3600) {
				fprintf(stderr, "invalid interval: %s\n", optarg);
				return -1;
			}
			cfg->interval = (int)value;
			break;
		case 'm':
			value = strtol(optarg, &end, 10);
			if (*optarg == '\0' || !end || *end != '\0' ||
			    value < 1 || value > 100000000) {
				fprintf(stderr, "invalid max-allocs: %s\n", optarg);
				return -1;
			}
			cfg->max_allocs = (unsigned int)value;
			break;
		case 'l':
			cfg->libc_path = optarg;
			break;
		case 'b':
			cfg->btf_path = optarg;
			break;
		case 'o':
			cfg->output_dir = optarg;
			break;
		case 'h':
			usage(argv[0]);
			return 1;
		default:
			usage(argv[0]);
			return -1;
		}
	}
	return 0;
}

struct libc_search {
	char *path;
};

/*
 * dl_iterate_phdr 的回调：从当前进程已加载的共享对象里找到名字包含 "libc.so"
 * 且可读取的映射，把它的文件路径写入 libc_search.path。
 * 找到第一个后就返回 1 终止遍历；返回 0 表示继续查找下一个。
 * 这样在目标设备上无需硬编码 libc 的绝对路径。
 */
static int libc_phdr_cb(struct dl_phdr_info *info, size_t size, void *data)
{
	struct libc_search *search = data;

	(void)size;
	if (!info->dlpi_name || !*info->dlpi_name)
		return 0;
	if (strstr(info->dlpi_name, "libc.so") == NULL)
		return 0;
	if (access(info->dlpi_name, R_OK) != 0)
		return 0;
	search->path = strdup(info->dlpi_name);
	return search->path ? 1 : 0;
}

/*
 * 确定要挂载 uprobe 的 libc 文件路径，优先级：
 * 1) 用户通过 --libc 显式指定；
 * 2) dl_iterate_phdr 从当前进程映射中找到的 libc；
 * 3) 常见 aarch64/x86_64 安装路径列表；
 * 4) 兜底返回 "libc.so.6"，让 libbpf 报出可读的挂载错误。
 * 返回值是 strdup 出来的堆内存，由调用方 free。
 */
static char *resolve_libc_path(const struct config *cfg)
{
	static const char *candidates[] = {
		"/lib/aarch64-linux-gnu/libc.so.6",
		"/usr/lib/aarch64-linux-gnu/libc.so.6",
		"/lib/x86_64-linux-gnu/libc.so.6",
		"/usr/lib/x86_64-linux-gnu/libc.so.6",
		"/lib64/libc.so.6",
		"/lib/libc.so.6",
		"/usr/lib/libc.so.6",
		"libc.so.6",
	};
	struct libc_search search = { NULL };
	unsigned int i;

	if (cfg->libc_path)
		return strdup(cfg->libc_path);

	dl_iterate_phdr(libc_phdr_cb, &search);
	if (search.path)
		return search.path;

	for (i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
		if (access(candidates[i], R_OK) == 0)
			return strdup(candidates[i]);
	}

	return strdup("libc.so.6");
}

/*
 * 把单个 BPF 程序挂到指定 libc 的某个符号上。
 * pid 固定传 -1 表示覆盖所有使用 libc 的进程，func_name 让 libbpf
 * 从 ELF 符号表解析函数偏移；retprobe 为 true 时挂载 uretprobe。
 * 返回非 NULL 表示挂载成功；失败时由调用方打印警告并跳过该符号，
 * 这样目标 libc 缺少个别符号时仍能采集其余函数。
 */
static struct bpf_link *attach_probe(struct bpf_program *prog,
				     const char *func, bool retprobe,
				     const char *lib_path)
{
	LIBBPF_OPTS(bpf_uprobe_opts, opts);

	opts.func_name = func;
	opts.retprobe = retprobe ? 1 : 0;
	return bpf_program__attach_uprobe_opts(prog, -1, lib_path, 0, &opts);
}

/*
 * 清空 allowed_pids map 的所有键。
 * 先把 key 收集到栈上数组再逐个删除，避免边遍历边删除导致漏项；
 * 数组容量受 MEMLEAK_PIDS_MAX 限制，不会无限增长。
 * 注意 BPF_MAP_GET_NEXT_KEY 从 key=0 开始只会返回比 0 大的键，
 * 因此过滤开关键（key=0）需要在调用方单独删除。
 */
static void clear_pid_map(struct bpf_map *map)
{
	unsigned int keys[MEMLEAK_PIDS_MAX + 1];
	unsigned int key = 0, next;
	int fd = bpf_map__fd(map);
	int n = 0, i;

	while (n <= MEMLEAK_PIDS_MAX &&
	       bpf_map_get_next_key(fd, &key, &next) == 0) {
		keys[n++] = next;
		key = next;
	}
	for (i = 0; i < n; i++)
		bpf_map_delete_elem(fd, &keys[i]);
}

/*
 * 解析逗号分隔的 PID 列表（例如 "123,456"）到 pids 数组。
 * 用 strtok_r 逐个切分，逐个用 strtol 校验，遇到非法 token 返回 -1；
 * max 限制输出数量，防止超过 allowed_pids map 的容量。
 * list 为 NULL 或空串时返回 0，表示没有显式指定 PID。
 */
static int parse_pid_tokens(const char *list, unsigned int *pids, int max)
{
	char buf[512];
	char *save = NULL, *tok;
	int n = 0;

	if (!list || !*list)
		return 0;
	if (strlen(list) >= sizeof(buf)) {
		fprintf(stderr, "pid list too long\n");
		return -1;
	}
	strcpy(buf, list);
	for (tok = strtok_r(buf, ",", &save); tok;
	     tok = strtok_r(NULL, ",", &save)) {
		char *end = NULL;
		long pid = strtol(tok, &end, 10);

		if (*tok == '\0' || !end || *end != '\0' || pid < 0 ||
		    pid > 0x7fffffff || n >= max) {
			fprintf(stderr, "invalid pid token: %s\n", tok);
			return -1;
		}
		pids[n++] = (unsigned int)pid;
	}
	return n;
}

/*
 * 判断进程名 comm 是否命中逗号分隔的 --name 列表。
 * 采用精确匹配（strcmp），因为 /proc/<pid>/comm 本身是内核截断后的进程名；
 * 返回值 1 表示命中、0 表示未命中、-1 表示列表过长被拒绝。
 * 列表被拷到栈上再切分，因此不会修改调用方传入的字符串。
 */
static int comm_matches(const char *comm, const char *list)
{
	char buf[512];
	char *save = NULL, *tok;

	if (!list || !*list)
		return 0;
	if (strlen(list) >= sizeof(buf))
		return -1;
	strcpy(buf, list);
	for (tok = strtok_r(buf, ",", &save); tok;
	     tok = strtok_r(NULL, ",", &save)) {
		if (strcmp(comm, tok) == 0)
			return 1;
	}
	return 0;
}

/*
 * 扫描 /proc，把进程名命中 --name 列表的 PID 追加到 pids 数组。
 * 每次快照都会重新扫描，因此新启动的匹配进程能被自动纳入过滤集合。
 * 只读取 /proc/<pid>/comm，并去掉结尾换行；无法读取的进程直接跳过。
 * count 既是已有 PID 数量，也用于限制总数不超过 max。
 */
static int add_pids_by_name(const char *list, unsigned int *pids, int max,
			    int *count)
{
	struct dirent *ent;
	DIR *dir = opendir("/proc");

	if (!dir)
		return -1;
	while ((ent = readdir(dir)) != NULL && *count < max) {
		char path[64], comm[64];
		int fd, len;
		unsigned int pid;
		int match;

		if (ent->d_name[0] < '0' || ent->d_name[0] > '9')
			continue;
		pid = (unsigned int)strtoul(ent->d_name, NULL, 10);
		snprintf(path, sizeof(path), "/proc/%u/comm", pid);
		fd = open(path, O_RDONLY);
		if (fd < 0)
			continue;
		len = read(fd, comm, sizeof(comm) - 1);
		close(fd);
		if (len <= 0)
			continue;
		comm[len] = '\0';
		if (comm[len - 1] == '\n')
			comm[len - 1] = '\0';
		match = comm_matches(comm, list);
		if (match < 0) {
			closedir(dir);
			return -1;
		}
		if (match)
			pids[(*count)++] = pid;
	}
	closedir(dir);
	return 0;
}

/*
 * 重建 BPF 侧的 allowed_pids map，使过滤规则与当前配置保持一致。
 * 若既没有 --pid 也没有 --name，则删除 key=0 开关，让 BPF 侧放行所有进程；
 * 否则先写 key=0 打开过滤，再写入显式 PID 与按进程名扫描得到的 PID。
 * 每次快照前调用一次，因此运行期间修改过滤条件也能生效；
 * 主程序在挂载探针前还会先调用一次，避免产生无过滤窗口的脏统计。
 */
static int sync_allowed_pids(struct memleak_bpf *skel, const struct config *cfg)
{
	unsigned int pids[MEMLEAK_PIDS_MAX + 1];
	unsigned int allow = 1, zero = MEMLEAK_PID_FILTER_ALL;
	int fd = bpf_map__fd(skel->maps.allowed_pids);
	int count = 0, i;

	clear_pid_map(skel->maps.allowed_pids);
	if (!cfg->pid_list && !cfg->name_list) {
		bpf_map_delete_elem(fd, &zero);
		return 0;
	}

	count = parse_pid_tokens(cfg->pid_list, pids, MEMLEAK_PIDS_MAX);
	if (count < 0)
		return -1;
	if (add_pids_by_name(cfg->name_list, pids, MEMLEAK_PIDS_MAX, &count) < 0)
		return -1;

	bpf_map_update_elem(fd, &zero, &allow, BPF_ANY);
	for (i = 0; i < count; i++)
		bpf_map_update_elem(fd, &pids[i], &allow, BPF_ANY);
	return 0;
}

/*
 * 把 stats 的 PERCPU 副本聚合成单份统计。
 * dst 已由调用方清零并预置 CPU0 的进程名；这里从 CPU1 开始累加所有计数，
 * 时间戳取各 CPU 的最大值以反映最近活跃时间。
 * 进程名从任意非空副本中取，避免事件发生在非 CPU0 时 comm 显示为空。
 */
static void sum_stat(struct memleak_stat *dst, struct memleak_stat *src,
		     int ncpus)
{
	int i;

	for (i = 1; i < ncpus; i++) {
		dst->alloc_calls += src[i].alloc_calls;
		dst->free_calls += src[i].free_calls;
		dst->alloc_ok += src[i].alloc_ok;
		dst->alloc_fail += src[i].alloc_fail;
		dst->alloc_bytes += src[i].alloc_bytes;
		dst->free_bytes += src[i].free_bytes;
		dst->live_bytes += src[i].live_bytes;
		dst->live_allocs += src[i].live_allocs;
		dst->unmatched_free += src[i].unmatched_free;
		dst->dropped += src[i].dropped;
		if (dst->last_active < src[i].last_active)
			dst->last_active = src[i].last_active;
	}
	for (i = 0; i < ncpus; i++) {
		if (src[i].comm[0]) {
			memcpy(dst->comm, src[i].comm, MEMLEAK_COMM_LEN);
			break;
		}
	}
}

/*
 * 遍历 stats map，把每个进程的 PERCPU 统计聚合成 views 数组中的一行。
 * 每次按 libbpf_num_possible_cpus() 分配一块临时缓冲区，避免栈上分配大数组；
 * max_views 限制单次输出进程数。返回实际读取到的进程数量，负数表示失败。
 */
static int read_stats(struct memleak_bpf *skel, struct proc_view *views,
		      int max_views)
{
	struct memleak_stat *percpu;
	unsigned int key = 0, next;
	int ncpus = libbpf_num_possible_cpus();
	int fd = bpf_map__fd(skel->maps.stats);
	int count = 0;

	if (ncpus <= 0)
		return -1;
	percpu = calloc(ncpus, sizeof(*percpu));
	if (!percpu)
		return -1;

	while (count < max_views &&
	       bpf_map_get_next_key(fd, &key, &next) == 0) {
		if (bpf_map_lookup_elem(fd, &next, percpu) == 0) {
			views[count].pid = next;
			memset(&views[count].stat, 0, sizeof(views[count].stat));
			memcpy(views[count].stat.comm, percpu[0].comm,
			       MEMLEAK_COMM_LEN);
			sum_stat(&views[count].stat, percpu, ncpus);
			count++;
		}
		key = next;
	}

	free(percpu);
	return count;
}

/*
 * 在用户态泄漏趋势表中查找 pid 对应的状态项。
 * 若不存在，则复用 last_seen 最旧（最久没出现）的槽位，相当于轻量 LRU 回收，
 * 避免表满后新进程无法被跟踪。找到或复用的槽位会重置为全零并设置 pid。
 */
static struct leak_state *find_state(struct leak_state *states, int max,
				     unsigned int pid)
{
	struct leak_state *oldest = NULL;
	int i;

	for (i = 0; i < max; i++) {
		if (states[i].pid == pid)
			return &states[i];
		if (!oldest || states[i].last_seen < oldest->last_seen)
			oldest = &states[i];
	}
	if (oldest) {
		memset(oldest, 0, sizeof(*oldest));
		oldest->pid = pid;
	}
	return oldest;
}

/*
 * 更新单个进程的泄漏趋势状态并返回本次快照的疑似泄漏标记。
 * 这是 leak 判定的唯一入口：stdout 打印与 CSV 写入共用同一次判定结果，
 * 避免两处各自更新 state->growth 导致增长被重复计数。
 *
 * 判定规则：与上一次快照相比，若 LIVE_B 或 LIVE_N 任一增长则 growth++，
 * 否则归零；growth 达到 MEMLEAK_GROWTH_THRESHOLD（2）时返回 1，
 * 相当于连续三次快照都在增长。首次出现的进程没有历史，不参与标记。
 */
static int update_leak_hint(struct leak_state *state,
			    struct memleak_stat *s,
			    unsigned long long snapshot)
{
	int leak = 0;

	if (state->last_seen != 0) {
		if (s->live_bytes > state->live_bytes ||
		    s->live_allocs > state->live_allocs)
			state->growth++;
		else
			state->growth = 0;
		if (state->growth >= MEMLEAK_GROWTH_THRESHOLD)
			leak = 1;
	}
	state->last_seen = snapshot;
	state->live_bytes = s->live_bytes;
	state->live_allocs = s->live_allocs;
	return leak;
}

/*
 * 为一次快照中的所有进程计算并缓存 leak 标记。
 * print_snapshot() 必须先调用本函数，随后 stdout 打印与 CSV 写入都直接读取
 * views[i].leak，保证两个输出使用完全一致的判定结果，且 growth 只更新一次。
 */
static void refresh_leak_hints(struct proc_view *views, int count,
			       struct leak_state *states,
			       unsigned long long snapshot)
{
	int i;

	for (i = 0; i < count; i++) {
		struct leak_state *state;

		views[i].leak = 0;
		state = find_state(states, MEMLEAK_STATS_MAX, views[i].pid);
		if (state)
			views[i].leak = update_leak_hint(state, &views[i].stat,
							 snapshot);
	}
}

/*
 * 打印一次完整快照（不含状态更新）。
 * 调用前需先执行 refresh_leak_hints()，本函数只读取 views[i].leak。
 * 输出后刷新 stdout，便于重定向到文件时也能及时看到进度。
 */
static void print_snapshot(struct proc_view *views, int count,
			   unsigned long long snapshot)
{
	int i;

	printf("\n=== snapshot %llu: %d process(es) ===\n", snapshot, count);
	printf("%-8s %-16s %10s %10s %12s %12s %14s %10s %10s %10s %8s\n",
	       "PID", "COMM", "ALLOC", "FREE", "ALLOC_B", "LIVE_B",
	       "LIVE_N", "FAIL", "UNMATCH", "DROP", "HINT");
	for (i = 0; i < count; i++) {
		struct memleak_stat *s = &views[i].stat;

		printf("%-8u %-16.16s %10llu %10llu %12llu %12llu %14llu %10llu %10llu %10llu %8s\n",
		       views[i].pid, s->comm[0] ? s->comm : "-",
		       s->alloc_calls, s->free_calls, s->alloc_bytes,
		       s->live_bytes, s->live_allocs, s->alloc_fail,
		       s->unmatched_free, s->dropped,
		       views[i].leak ? "LEAK?" : "-");
	}
	fflush(stdout);
}

/*
 * 把 CSV 列名写到刚创建的文件。字段顺序须与下方 csv_write_snapshot()
 * 的数据行严格一致：时间戳、快照序号、PID、进程名，随后是 memleak_stat
 * 中的各计数器与疑似泄漏标记。
 */
static void csv_write_header(FILE *fp)
{
	fprintf(fp, "timestamp,snapshot,pid,comm,alloc_calls,free_calls,"
	       "alloc_ok,alloc_fail,alloc_bytes,free_bytes,live_bytes,"
	       "live_allocs,unmatched_free,dropped,hint\n");
}

/*
 * 按 RFC 4180 风格写出进程名：整段用双引号包裹，内部双引号写成两个。
 * comm 可能含逗号或引号，转义可保证每行列数稳定。返回值 0 成功，非 0 失败。
 */
static int csv_write_comm(FILE *fp, const char *comm)
{
	const char *p;

	if (fputc('"', fp) == EOF)
		return -1;
	for (p = comm; *p; p++) {
		if (*p == '"') {
			if (fputc('"', fp) == EOF)
				return -1;
		}
		if (fputc(*p, fp) == EOF)
			return -1;
	}
	if (fputc('"', fp) == EOF)
		return -1;
	return 0;
}

/*
 * 输出文件失败时打印一次包含完整路径与原因的警告，并禁用后续文件写入。
 * 用 w->disabled 保证警告只出现一次，避免目录不可写时每轮刷屏；
 * 禁用后 stdout 快照不受任何影响。
 */
static void csv_writer_disable(struct csv_writer *w, const char *reason)
{
	if (!w->disabled) {
		fprintf(stderr,
			"warning: CSV output to %s disabled: %s; stdout continues\n",
			w->path, reason);
		w->disabled = 1;
	}
	if (w->fp) {
		fclose(w->fp);
		w->fp = NULL;
	}
}

/*
 * 以当前本地时间生成 CSV 文件路径并写入 w->path：
 *   <dir>/memleak-stats-YYYYMMDD-HHMMSS.log
 * 首次启动与每次轮转共用此函数。返回 0 成功，非 0 表示路径过长。
 */
static int csv_make_path(struct csv_writer *w, time_t now)
{
	char stamp[32];
	struct tm *tm;
	int n;

	tm = localtime(&now);
	if (!tm || strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", tm) == 0)
		snprintf(stamp, sizeof(stamp), "unknown");

	n = snprintf(w->path, sizeof(w->path), "%s/%s-%s.log",
		     w->dir, MEMLEAK_CSV_BASENAME, stamp);
	return (n < 0 || (size_t)n >= sizeof(w->path)) ? -1 : 0;
}

/*
 * 在写快照前检查是否达到新建文件的周期（12 小时）。
 * 计时起点是当前文件首次打开的时刻 w->opened_at，因此新文件会重新计时。
 * 轮转时先把缓冲区刷盘并关闭旧文件，再用当前时间生成新文件名并把 w->fp 置空；
 * 下一次写入会以 "a+" 打开这个新路径，由于文件名带时间戳几乎不会已存在，
 * 等同于新建文件并写表头。没有固定入口文件，也无需 rename。
 * 路径过长时禁用文件输出（告警一次），不影响采集与 stdout。
 */
static void csv_rotate_if_needed(struct csv_writer *w, time_t now)
{
	if (w->disabled || !w->fp)
		return;
	if (now - w->opened_at < MEMLEAK_ROTATE_SEC)
		return;

	if (fflush(w->fp) != 0) {
		csv_writer_disable(w, "flush failed before rotate");
		return;
	}
	fclose(w->fp);
	w->fp = NULL;

	if (csv_make_path(w, now) < 0) {
		csv_writer_disable(w, "new CSV path too long");
		return;
	}

	fprintf(stderr, "CSV rotated: now writing %s\n", w->path);
	w->opened_at = now;
}

/*
 * 把一次快照以 CSV 追加到活跃文件，必要时先轮转。
 * 首次调用时拼接路径并以追加模式打开；用 fopen("a+") 后读当前位置是否为 0
 * 判断文件是否为空，为空则先写表头。之后每个进程一行，写入后 fflush。
 * 目录不存在、无写权限、写入或 fflush 失败都会禁用文件输出并告警一次，
 * 但绝不终止主循环；本函数在 w->disabled 时直接返回。
 */
static void csv_write_snapshot(struct csv_writer *w,
			       struct proc_view *views, int count,
			       unsigned long long snapshot)
{
	char ts[32];
	time_t now;
	struct tm *tm;
	int i;

	if (w->disabled)
		return;

	now = time(NULL);
	csv_rotate_if_needed(w, now);
	if (w->disabled)
		return;

	if (!w->fp) {
		long pos;

		w->fp = fopen(w->path, "a+");
		if (!w->fp) {
			csv_writer_disable(w, strerror(errno));
			return;
		}
		w->opened_at = now;
		if (fseek(w->fp, 0, SEEK_END) != 0 ||
		    (pos = ftell(w->fp)) < 0) {
			csv_writer_disable(w, "cannot tell file position");
			return;
		}
		if (pos == 0) {
			csv_write_header(w->fp);
			if (ferror(w->fp)) {
				csv_writer_disable(w, "cannot write header");
				return;
			}
		}
	}

	tm = localtime(&now);
	if (tm && strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", tm) == 0)
		snprintf(ts, sizeof(ts), "unknown");
	else if (!tm)
		snprintf(ts, sizeof(ts), "unknown");

	for (i = 0; i < count; i++) {
		struct memleak_stat *s = &views[i].stat;

		if (fprintf(w->fp, "%s,%llu,%u,", ts, snapshot, views[i].pid) < 0 ||
		    csv_write_comm(w->fp, s->comm[0] ? s->comm : "-") < 0 ||
		    fprintf(w->fp,
			    ",%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%s\n",
			    s->alloc_calls, s->free_calls, s->alloc_ok,
			    s->alloc_fail, s->alloc_bytes, s->free_bytes,
			    s->live_bytes, s->live_allocs, s->unmatched_free,
			    s->dropped, views[i].leak ? "LEAK?" : "") < 0) {
			csv_writer_disable(w, "write failed");
			return;
		}
	}

	if (fflush(w->fp) != 0) {
		csv_writer_disable(w, "flush failed");
		return;
	}
}

/*
 * 关闭 CSV 文件；由主流程退出前调用，确保缓冲数据落盘。
 */
static void csv_writer_close(struct csv_writer *w)
{
	if (w->fp) {
		fclose(w->fp);
		w->fp = NULL;
	}
}

/*
 * 通过 /proc/<pid> 是否存在判断进程是否仍在运行。
 * 这是用户态清理逻辑的依据：进程退出后 BPF map 里的统计不会自动消失，
 * 需要在下一次快照前由用户态主动回收。
 */
static bool process_alive(unsigned int pid)
{
	char path[64];

	snprintf(path, sizeof(path), "/proc/%u", pid);
	return access(path, F_OK) == 0;
}

/*
 * 删除 allocs map 中属于指定 pid 的所有分配记录。
 * 每次最多扫描/删除 MEMLEAK_CLEANUP_BATCH 条，避免进程退出时一次性遍历
 * 整个大 map 导致快照卡顿；未处理的记录会在后续快照中继续清理。
 * 先收集键再删除，避免在遍历过程中修改 map 造成遗漏。
 */
static int delete_allocs_for_pid(struct bpf_map *map, unsigned int pid)
{
	struct memleak_alloc_key keys[MEMLEAK_CLEANUP_BATCH];
	struct memleak_alloc_key key = { 0 }, next;
	int fd = bpf_map__fd(map);
	int n = 0, deleted = 0;

	while (n < MEMLEAK_CLEANUP_BATCH &&
	       bpf_map_get_next_key(fd, &key, &next) == 0) {
		if (next.pid == pid)
			keys[n++] = next;
		key = next;
	}
	while (n > 0) {
		bpf_map_delete_elem(fd, &keys[--n]);
		deleted++;
	}
	return deleted;
}

/*
 * 清理已退出进程留下的状态：删除 stats 条目、对应的 allocs 记录，
 * 以及用户态泄漏趋势表中的历史状态。
 * 先把 stats 的键收集到数组再处理，避免遍历时删除导致迭代错乱；
 * 处理上限为 MEMLEAK_STATS_MAX，保证单次清理耗时可控。
 */
static void cleanup_gone_processes(struct memleak_bpf *skel,
				   struct leak_state *states)
{
	unsigned int keys[MEMLEAK_STATS_MAX];
	unsigned int key = 0, next;
	int fd = bpf_map__fd(skel->maps.stats);
	int n = 0, i, j;

	while (n < MEMLEAK_STATS_MAX &&
	       bpf_map_get_next_key(fd, &key, &next) == 0) {
		keys[n++] = next;
		key = next;
	}
	for (i = 0; i < n; i++) {
		if (process_alive(keys[i]))
			continue;
		bpf_map_delete_elem(fd, &keys[i]);
		delete_allocs_for_pid(skel->maps.allocs, keys[i]);
		for (j = 0; j < MEMLEAK_STATS_MAX; j++) {
			if (states[j].pid == keys[i])
				memset(&states[j], 0, sizeof(states[j]));
		}
	}
}

/*
 * 清理 pending map 中长时间未被 return 探针消费的陈旧项。
 * entry 与 return 因进程退出、longjmp 或探针丢失而配对失败时，
 * 这些项会一直占用 map；这里用单调递增时钟判断超过 TTL 的条目并删除。
 * 每次最多删除 MEMLEAK_CLEANUP_BATCH 条，避免阻塞快照输出。
 */
static void cleanup_stale_pending(struct memleak_bpf *skel)
{
	struct memleak_pending_key key = {}, next;
	struct memleak_pending_val val;
	struct timespec now;
	unsigned long long now_ns;
	int fd = bpf_map__fd(skel->maps.pending);
	int deleted = 0;

	clock_gettime(CLOCK_MONOTONIC, &now);
	now_ns = (unsigned long long)now.tv_sec * 1000000000ULL + now.tv_nsec;

	while (deleted < MEMLEAK_CLEANUP_BATCH &&
	       bpf_map_get_next_key(fd, &key, &next) == 0) {
		if (bpf_map_lookup_elem(fd, &next, &val) == 0 &&
		    now_ns - val.ts > MEMLEAK_PENDING_TTL_NS) {
			bpf_map_delete_elem(fd, &next);
			deleted++;
		}
		key = next;
	}
}

/*
 * libbpf 日志回调：把所有级别的诊断信息统一写到 stderr，
 * 便于把 stdout 的快照表格重定向到文件时仍然能看到加载/挂载错误。
 * level 参数在本工具中不做区分，因此显式忽略。
 */
static int libbpf_print_fn(enum libbpf_print_level level, const char *format,
			   va_list args)
{
	(void)level;
	return vfprintf(stderr, format, args);
}

/*
 * 工具主流程：
 * 1) 解析参数、解析 libc 路径、安装信号处理器；
 * 2) 打开 skeleton，可按 --btf 指定 target BTF 以适配缺少内核 BTF 的设备，
 *    并在加载前设置 allocs map 容量；
 * 3) 先同步过滤规则再挂载所有 uprobe/uretprobe，避免无过滤窗口产生脏统计；
 *    任一符号挂载失败只打印警告，全部失败才退出；
 * 4) 主循环周期性同步过滤、读取快照、刷新 leak 标记，同时输出到 stdout
 *    与 CSV 文件，再清理退出进程与陈旧 pending，然后睡眠；
 * 5) 收到 SIGINT/SIGTERM 后关闭 CSV 文件、销毁 skeleton、释放路径字符串并返回。
 * 返回 0 表示正常结束，非 0 表示参数错误或 BPF 初始化失败。
 */
int main(int argc, char **argv)
{
	struct proc_view views[MEMLEAK_STATS_MAX];
	struct leak_state states[MEMLEAK_STATS_MAX] = {};
	struct memleak_bpf *skel = NULL;
	struct csv_writer csv = {};
	struct config cfg;
	char *lib_path = NULL;
	unsigned long long snapshot = 0;
	int attached = 0, ret = 1, err;

	err = parse_args(argc, argv, &cfg);
	if (err < 0)
		return 1;
	if (err > 0)
		return 0;

	err = snprintf(csv.dir, sizeof(csv.dir), "%s", cfg.output_dir);
	if (err < 0 || (size_t)err >= sizeof(csv.dir)) {
		fprintf(stderr,
			"warning: output-dir path too long; CSV output disabled\n");
		csv.disabled = 1;
	}
	if (!csv.disabled && csv_make_path(&csv, time(NULL)) < 0) {
		fprintf(stderr,
			"warning: output-dir path too long; CSV output disabled\n");
		csv.disabled = 1;
	}

	libbpf_set_print(libbpf_print_fn);
	lib_path = resolve_libc_path(&cfg);
	if (!lib_path) {
		fprintf(stderr, "Failed to resolve libc path\n");
		return 1;
	}
	printf("Using libc: %s\n", lib_path);

	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);

	{
		LIBBPF_OPTS(bpf_object_open_opts, open_opts);

		if (cfg.btf_path)
			open_opts.btf_custom_path = cfg.btf_path;
		skel = memleak_bpf__open_opts(&open_opts);
	}
	if (!skel) {
		fprintf(stderr, "Failed to open BPF skeleton\n");
		goto cleanup;
	}
	bpf_map__set_max_entries(skel->maps.allocs, cfg.max_allocs);
	err = memleak_bpf__load(skel);
	if (err) {
		fprintf(stderr, "Failed to load BPF skeleton: %d\n", err);
		goto cleanup;
	}
	if (sync_allowed_pids(skel, &cfg) < 0) {
		fprintf(stderr, "Failed to sync allowed PIDs\n");
		goto cleanup;
	}

#define ATTACH(field, func, is_ret)					\
	do {								\
		skel->links.field = attach_probe(skel->progs.field,	\
						 (func), (is_ret),	\
						 lib_path);		\
		if (skel->links.field)					\
			attached++;					\
		else							\
			fprintf(stderr, "skip %s (\"%s\"): %s\n",	\
				#field, (func), strerror(errno));	\
	} while (0)

	ATTACH(memleak_malloc_entry, "malloc", false);
	ATTACH(memleak_malloc_exit, "malloc", true);
	ATTACH(memleak_calloc_entry, "calloc", false);
	ATTACH(memleak_calloc_exit, "calloc", true);
	ATTACH(memleak_realloc_entry, "realloc", false);
	ATTACH(memleak_realloc_exit, "realloc", true);
	ATTACH(memleak_free_entry, "free", false);
	ATTACH(memleak_posix_memalign_entry, "posix_memalign", false);
	ATTACH(memleak_posix_memalign_exit, "posix_memalign", true);
	ATTACH(memleak_memalign_entry, "memalign", false);
	ATTACH(memleak_memalign_exit, "memalign", true);
#undef ATTACH

	if (attached == 0) {
		fprintf(stderr, "No allocator uprobe could be attached\n");
		goto cleanup;
	}
	printf("Attached %d probes. Press Ctrl-C to stop.\n", attached);

	while (!stopping) {
		struct timespec delay = { .tv_sec = cfg.interval };
		int count;

		if (sync_allowed_pids(skel, &cfg) < 0) {
			fprintf(stderr, "Failed to sync allowed PIDs\n");
			goto cleanup;
		}
		count = read_stats(skel, views, MEMLEAK_STATS_MAX);
		if (count < 0) {
			fprintf(stderr, "Failed to read statistics\n");
			goto cleanup;
		}
		++snapshot;
		refresh_leak_hints(views, count, states, snapshot);
		print_snapshot(views, count, snapshot);
		csv_write_snapshot(&csv, views, count, snapshot);
		cleanup_gone_processes(skel, states);
		cleanup_stale_pending(skel);
		nanosleep(&delay, NULL);
	}

	ret = 0;

cleanup:
	csv_writer_close(&csv);
	free(lib_path);
	if (skel)
		memleak_bpf__destroy(skel);
	return ret;
}
