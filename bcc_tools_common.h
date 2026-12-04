/* SPDX-License-Identifier: (LGPL-2.1 OR BSD-2-Clause) */
/*
 * 本文件是本变更中所有 libbpf 工具共用的用户态辅助代码。
 *
 * 设计目标：把每个工具都要重复实现的“信号停止、参数解析、PID 过滤、
 * kallsyms 查询、USDT 挂载、perf buffer 阻塞消费、事件丢失统计”集中到
 * 一处，使各工具只需关注自身的 BPF 程序与输出格式。
 *
 * 注意：所有等待都使用阻塞式 poll 或定时睡眠，不允许忙等；这与项目的
 * 嵌入式多任务约束一致，空闲时不会占用处理器。
 *
 * 本头文件只被用户态 C 文件包含，使用 static inline 定义避免引入额外的
 * 源文件与链接规则；每个工具的可执行文件都是独立翻译单元，因此各自的
 * 静态状态互不干扰。
 */
#ifndef __BCC_TOOLS_COMMON_H__
#define __BCC_TOOLS_COMMON_H__

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <bpf/bpf.h>
#include <bpf/libbpf.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * BPF 侧 struct bcc_tool_event 的用户态镜像定义。字段顺序、宽度和数组长度
 * 必须与 bpf 头中的定义严格一致；bpf 头不能包含进用户态代码，因此在这里
 * 用标准整数类型重复定义，避免引入 BPF 专用类型。
 */
struct bcc_event_header {
	uint32_t pid;
	uint32_t uid;
	int64_t ts_ns;
	char comm[16];
};

struct bcc_tool_event {
	struct bcc_event_header header;
	uint64_t a;
	uint64_t b;
	uint64_t c;
	uint64_t d;
	char s1[64];
	char s2[256];
};

/*
 * 全局停止标志：信号处理器只设置它，不执行复杂清理，以保证异步信号安全。
 * 主循环每次阻塞等待返回后检查该标志，再统一卸载探针并释放资源。
 */
static volatile sig_atomic_t bcc_stopping;

/*
 * libbpf 日志回调：把所有级别诊断写到 stderr，使 stdout 可以安全重定向
 * 为纯事件输出。level 参数不改变行为，因此显式忽略。
 * 返回值是写入的字符数，负值表示写入失败。
 */
static inline int bcc_libbpf_print(enum libbpf_print_level level,
				   const char *format, va_list args)
{
	(void)level;
	return vfprintf(stderr, format, args);
}

/*
 * 信号处理函数：把 SIGINT/SIGTERM 转换为停止标志。
 * sig 参数本身不参与判断，任何受支持的信号都意味着用户要求退出。
 */
static inline void bcc_on_signal(int sig)
{
	(void)sig;
	bcc_stopping = 1;
}

/*
 * 安装 SIGINT/SIGTERM 处理器。工具应在创建 skeleton 之前调用，
 * 这样即使在加载阶段被中断也能通过标志安全退出。
 */
static inline void bcc_install_signals(void)
{
	signal(SIGINT, bcc_on_signal);
	signal(SIGTERM, bcc_on_signal);
}

/*
 * 把 bpf_object_open_opts 的 btf_custom_path 设置为用户指定的 BPF ELF 文件。
 * 目标内核缺少 /sys/kernel/btf/vmlinux 时，libbpf 用该文件中的 BTF 完成
 * CO-RE 重定位；opts 由调用方提供，生命周期也在调用方。
 */
static inline void bcc_set_btf_path(struct bpf_object_open_opts *opts,
				    const char *btf_path)
{
	if (opts && btf_path)
		opts->btf_custom_path = btf_path;
}

/*
 * 解析逗号分隔的 PID 列表，例如 "123,456"，写入调用方提供的数组。
 * pids 容量由 max 限制；遇到空 token、非数字、负数或超出上限时返回 -1，
 * 避免把非法输入传递到 BPF map。list 为 NULL 或空串时返回 0。
 * 返回成功解析的 PID 个数。
 */
static inline int bcc_parse_pid_list(const char *list, unsigned int *pids,
				     int max)
{
	char buf[512];
	char *save = NULL, *tok;
	int n = 0;

	if (!list || !*list)
		return 0;
	if (strlen(list) >= sizeof(buf)) {
		fprintf(stderr, "PID 列表过长\n");
		return -1;
	}
	strcpy(buf, list);
	for (tok = strtok_r(buf, ",", &save); tok;
	     tok = strtok_r(NULL, ",", &save)) {
		char *end = NULL;
		long pid = strtol(tok, &end, 10);

		if (*tok == '\0' || !end || *end != '\0' || pid < 0 ||
		    pid > 0x7fffffff || n >= max) {
			fprintf(stderr, "非法 PID: %s\n", tok);
			return -1;
		}
		pids[n++] = (unsigned int)pid;
	}
	return n;
}

/*
 * 判断 pid 是否命中逗号分隔的 PID 列表。采用精确匹配，避免字符串前缀
 * 造成误命中；list 为空表示不过滤，返回 true。
 * 列表被复制到栈上再切分，因此不会修改调用方传入的字符串。
 */
static inline bool bcc_pid_in_list(unsigned int pid, const char *list)
{
	char buf[512];
	char *save = NULL, *tok;
	bool hit = false;

	if (!list || !*list)
		return true;
	if (strlen(list) >= sizeof(buf))
		return false;
	strcpy(buf, list);
	for (tok = strtok_r(buf, ",", &save); tok;
	     tok = strtok_r(NULL, ",", &save)) {
		char *end = NULL;
		long want = strtol(tok, &end, 10);

		if (*tok == '\0' || !end || *end != '\0') {
			fprintf(stderr, "非法 PID: %s\n", tok);
			return false;
		}
		if ((unsigned long)want == pid) {
			hit = true;
			break;
		}
	}
	return hit;
}

/*
 * 解析采样间隔（秒）。允许范围 1..3600：0 间隔会造成忙等，
 * 过大的间隔会让用户在交互式工具中等待过久。
 * 返回 0 表示成功，非 0 表示参数非法。
 */
static inline int bcc_parse_interval(const char *text, int *out)
{
	char *end = NULL;
	long value;

	if (!text || !*text || !out)
		return -1;
	value = strtol(text, &end, 10);
	if (*end != '\0' || value < 1 || value > 3600)
		return -1;
	*out = (int)value;
	return 0;
}

/*
 * 从 /proc/kallsyms 查询内核符号地址。结果写入 addr，找到返回 0，
 * 未找到或读取失败返回 -1。这里使用阻塞式文件读取，不轮询、不忙等。
 *
 * 注意：普通用户在很多内核上只能看到地址 0；调用方应把它视为“地址不可见”，
 * 改用 libbpf 按符号名挂载，而不是用 0 地址强行挂载。
 */
static inline int bcc_kallsyms_lookup(const char *name,
				      unsigned long long *addr)
{
	char line[512];
	FILE *fp;

	if (!name || !addr)
		return -1;
	fp = fopen("/proc/kallsyms", "r");
	if (!fp)
		return -1;
	while (fgets(line, sizeof(line), fp)) {
		unsigned long long value;
		char type, sym[256];

		if (sscanf(line, "%llx %c %255s", &value, &type, sym) != 3)
			continue;
		if (strcmp(sym, name) == 0) {
			fclose(fp);
			if (value == 0)
				return -1;
			*addr = value;
			return 0;
		}
	}
	fclose(fp);
	return -1;
}

/*
 * 按 provider:name 的形式挂载 USDT 探针。pid 传 -1 表示所有进程，
 * 0 表示当前进程；binary_path 是包含 USDT note 的可执行文件或共享库路径。
 * 返回 libbpf link 指针，失败返回 NULL 并设置 errno。
 *
 * 探针不存在时 errno 通常是 ENOENT，调用方应打印明确提示而不是崩溃。
 */
static inline struct bpf_link *bcc_attach_usdt(struct bpf_program *prog,
					       pid_t pid, const char *binary_path,
					       const char *provider,
					       const char *probe_name)
{
	LIBBPF_OPTS(bpf_usdt_opts, opts);

	return bpf_program__attach_usdt(prog, pid, binary_path, provider,
					probe_name, &opts);
}

/*
 * perf buffer 丢事件回调：libbpf 在内核侧环形缓冲溢出时调用它。
 * lost_cnt 是本次发现的丢失数量，累计到全局计数器并在 stderr 输出一次
 * 提示；计数可被工具在主循环中读取并加入输出，避免静默丢失。
 */
struct bcc_loss_stats {
	unsigned long long lost;
	int warned;
};

static inline void bcc_perf_lost_cb(void *ctx, int cpu, __u64 lost_cnt)
{
	struct bcc_loss_stats *stats = ctx;

	(void)cpu;
	if (!stats)
		return;
	stats->lost += (unsigned long long)lost_cnt;
	if (!stats->warned) {
		fprintf(stderr,
			"警告：perf buffer 发生事件丢失，后续输出会给出累计计数\n");
		stats->warned = 1;
	}
}

/*
 * 对 perf buffer 执行一次阻塞等待。timeout_ms 为最长等待毫秒数：
 * 有事件时立即返回，超时返回 0，被信号打断返回 0 让主循环检查停止标志。
 * 该函数不会自发重试，因此不存在占用 CPU 的忙等循环。
 * 返回 perf_buffer__poll 的原始结果，负值表示真正的错误。
 */
static inline int bcc_perf_poll(struct perf_buffer *pb, int timeout_ms)
{
	int err = perf_buffer__poll(pb, timeout_ms);

	if (err == -EINTR)
		return 0;
	return err;
}

#ifdef __cplusplus
}
#endif

#endif /* __BCC_TOOLS_COMMON_H__ */
