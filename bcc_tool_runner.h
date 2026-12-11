/* SPDX-License-Identifier: (LGPL-2.1 OR BSD-2-Clause) */
/*
 * 所有移植工具共用的用户态运行器。
 *
 * 它负责解析通用参数、打开/加载 skeleton、按配置挂载探针、以阻塞方式
 * 消费 perf buffer 或周期性读取 map，并在退出时统一释放资源。各工具只需
 * 提供“挂哪些程序、打印什么字段”，从而避免 101 个工具重复实现同一套
 * libbpf 生命周期代码。
 *
 * 等待策略：perf 模式使用 perf_buffer__poll 的超时阻塞，map 模式使用
 * nanosleep；两者都不会在空闲时占用处理器。
 */
#ifndef __BCC_TOOL_RUNNER_H__
#define __BCC_TOOL_RUNNER_H__

#include <getopt.h>
#include <signal.h>
#include <time.h>

#include <bpf/bpf.h>
#include <bpf/libbpf.h>

#include "bcc_tools_common.h"

/* libbpf 不同版本对 ARRAY_SIZE 的定义位置不一致，这里给出兜底定义。 */
#ifndef ARRAY_SIZE
#define ARRAY_SIZE(arr) (sizeof(arr) / sizeof((arr)[0]))
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* 探针挂载类型，覆盖原 BCC 工具实际使用的全部来源。 */
enum bcc_attach_kind {
	BCC_ATTACH_KPROBE = 0,
	BCC_ATTACH_KRETROBE,
	BCC_ATTACH_TRACEPOINT,
	BCC_ATTACH_RAW_TRACEPOINT,
	BCC_ATTACH_UPROBE,
	BCC_ATTACH_URETROBE,
	BCC_ATTACH_USDT,
};

/*
 * 单个探针的挂载描述。prog 是 BPF ELF 中的程序名；target 对 kprobe 是内核
 * 函数名，对 tracepoint 是事件名，对 uprobe 是符号名；provider 仅用于
 * tracepoint 类别与 USDT provider；path 是 uprobe/USDT 的目标二进制路径。
 */
struct bcc_attach_spec {
	enum bcc_attach_kind kind;
	const char *prog;
	const char *target;
	const char *provider;
	const char *path;
	pid_t pid;
};

/* 工具运行配置：由各工具的 main 在函数内填充并传给运行器。 */
struct bcc_runner_cfg {
	const char *name;
	const char *description;
	struct bcc_loss_stats loss;
	struct bcc_attach_spec *specs;
	int nspecs;
	void (*print_event)(const struct bcc_tool_event *ev, void *ctx);
	void *print_ctx;
	int (*snapshot)(struct bpf_object *obj, void *ctx);
	int interval_sec;
	int use_perf;
};

/*
 * perf buffer 事件回调：把用户数据解释为共用事件结构后交给工具自己的
 * 打印函数。size 小于结构时忽略，避免读取越界。
 */
static inline void bcc_runner_sample_cb(void *ctx, int cpu, void *data,
					__u32 size)
{
	struct bcc_runner_cfg *cfg = ctx;
	const struct bcc_tool_event *ev = data;

	(void)cpu;
	if (size < sizeof(*ev) || !cfg || !cfg->print_event)
		return;
	cfg->print_event(ev, cfg->print_ctx);
}

/*
 * 默认事件打印函数：把共用事件结构按稳定顺序输出。各工具在后续运行时
 * 精调阶段可以替换为自己的打印函数，当前阶段先保证所有工具都有可编译、
 * 可解释的输出路径。字段含义：时间为单调时钟纳秒，a/b/c/d 为工具特定
 * 数值，s1/s2 为工具特定字符串（如路径、进程名或参数）。
 */
static inline void bcc_runner_print_event(const struct bcc_tool_event *ev,
					   void *ctx)
{
	(void)ctx;
	printf("%lld %u %-16.16s %llu %llu %llu %llu %s %s\n",
	       (long long)ev->header.ts_ns, ev->header.pid,
	       ev->header.comm, (unsigned long long)ev->a,
	       (unsigned long long)ev->b, (unsigned long long)ev->c,
	       (unsigned long long)ev->d, ev->s1, ev->s2);
	fflush(stdout);
}

/*
 * perf buffer 丢失事件回调的适配层：libbpf 把 bcc_runner_cfg 作为上下文
 * 传回，这里取出内嵌的丢失计数器并更新，避免再引入全局状态。
 */
static inline void bcc_runner_lost_cb(void *ctx, int cpu, __u64 lost_cnt)
{
	struct bcc_runner_cfg *cfg = ctx;

	if (cfg)
		bcc_perf_lost_cb(&cfg->loss, cpu, lost_cnt);
}

/*
 * 按配置挂载单个探针。成功返回 link 指针，失败返回 NULL 并设置 errno。
 * 调用方对失败探针只打印警告，其他探针继续挂载，满足“能力缺失可降级”
 * 的需求。
 */
static inline struct bpf_link *bcc_runner_attach(struct bpf_object *obj,
						 const struct bcc_attach_spec *s)
{
	struct bpf_program *prog = bpf_object__find_program_by_name(obj, s->prog);

	if (!prog) {
		errno = ENOENT;
		return NULL;
	}

	switch (s->kind) {
	case BCC_ATTACH_KPROBE:
		return bpf_program__attach_kprobe(prog, false, s->target);
	case BCC_ATTACH_KRETROBE:
		return bpf_program__attach_kprobe(prog, true, s->target);
	case BCC_ATTACH_TRACEPOINT:
		return bpf_program__attach_tracepoint(prog, s->provider,
						     s->target);
	case BCC_ATTACH_RAW_TRACEPOINT:
		return bpf_program__attach_raw_tracepoint(prog, s->target);
	case BCC_ATTACH_UPROBE: {
		LIBBPF_OPTS(bpf_uprobe_opts, opts);

		opts.func_name = s->target;
		opts.retprobe = false;
		return bpf_program__attach_uprobe_opts(prog, s->pid, s->path,
						       0, &opts);
	}
	case BCC_ATTACH_URETROBE: {
		LIBBPF_OPTS(bpf_uprobe_opts, opts);

		opts.func_name = s->target;
		opts.retprobe = true;
		return bpf_program__attach_uprobe_opts(prog, s->pid, s->path,
						       0, &opts);
	}
	case BCC_ATTACH_USDT:
		return bcc_attach_usdt(prog, s->pid, s->path, s->provider,
				       s->target);
	}
	errno = EINVAL;
	return NULL;
}

/*
 * 打印通用帮助。各工具可以扩展自己的选项说明，但 -p/-i/-b/-h 由运行器
 * 统一提供，保证所有工具的参数行为一致。
 */
static inline void bcc_runner_usage(const char *prog,
				    const struct bcc_runner_cfg *cfg)
{
	printf("用法: %s [选项]\n\n%s\n\n", prog,
	       cfg->description ? cfg->description : "");
	printf("选项:\n"
	       "  -p, --pid PID       只观测指定 PID（0 表示所有进程）\n"
	       "  -i, --interval SEC  输出或快照间隔秒数（默认 %d）\n"
	       "  -b, --btf PATH      内核缺少 BTF 时使用的 BPF 目标文件\n"
	       "  -h, --help          显示本帮助\n",
	       cfg->interval_sec > 0 ? cfg->interval_sec : 1);
}

/*
 * 工具主流程的通用实现。skel_obj 是 skeleton 中的 bpf_object，load/destroy
 * 是由工具宏生成的类型适配函数。返回 0 表示正常退出，非 0 表示参数错误或
 * BPF 初始化失败。
 */
static inline int bcc_runner_exec(int argc, char **argv,
				  struct bpf_object *skel_obj,
				  int (*load)(void *), void (*destroy)(void *),
				  void *skel, struct bcc_runner_cfg *cfg)
{
	static const struct option long_opts[] = {
		{ "pid", required_argument, NULL, 'p' },
		{ "interval", required_argument, NULL, 'i' },
		{ "btf", required_argument, NULL, 'b' },
		{ "help", no_argument, NULL, 'h' },
		{ NULL, 0, NULL, 0 },
	};
	struct bpf_link *links[32] = {};
	struct perf_buffer *pb = NULL;
	struct bpf_map *cfg_map, *events_map;
	const char *btf_path = NULL;
	unsigned int filter_pid = 0;
	int interval = cfg->interval_sec > 0 ? cfg->interval_sec : 1;
	int attached = 0, err, i, ret = 1;
	LIBBPF_OPTS(bpf_object_open_opts, dummy_opts);

	(void)dummy_opts;
	libbpf_set_print(bcc_libbpf_print);

	for (;;) {
		int opt = getopt_long(argc, argv, "p:i:b:h", long_opts, NULL);

		if (opt == -1)
			break;
		switch (opt) {
		case 'p':
			filter_pid = (unsigned int)strtoul(optarg, NULL, 10);
			break;
		case 'i':
			if (bcc_parse_interval(optarg, &interval) < 0) {
				fprintf(stderr, "非法间隔: %s\n", optarg);
				return 1;
			}
			break;
		case 'b':
			btf_path = optarg;
			break;
		case 'h':
			bcc_runner_usage(argv[0], cfg);
			return 0;
		default:
			bcc_runner_usage(argv[0], cfg);
			return 1;
		}
	}

	/* BTF 路径已在工具宏打开 skeleton 时设置，这里只需保留参数解析。 */
	(void)btf_path;
	bcc_install_signals();

	err = load(skel);
	if (err) {
		fprintf(stderr, "加载 BPF 程序失败: %d\n", err);
		goto cleanup;
	}

	/*
	 * 加载成功后 map fd 才有效，此时才能写入 PID 过滤值。若在 load 之前
	 * 写入，bpf_map__fd() 返回 -1，更新会静默失败，过滤值保持 0（允许
	 * 所有 PID），表现为 --pid 参数完全不生效。这里显式检查返回值，便于
	 * 在设备上区分“过滤未生效”和“事件本身未产生”。
	 */
	cfg_map = bpf_object__find_map_by_name(skel_obj, "cfg");
	if (cfg_map) {
		__u32 key = 0, value = (__u32)filter_pid;
		int fd = bpf_map__fd(cfg_map);

		if (bpf_map_update_elem(fd, &key, &value, BPF_ANY) < 0)
			fprintf(stderr, "写入 PID 过滤值失败: %s\n",
				strerror(errno));
	}

	for (i = 0; i < cfg->nspecs && i < (int)ARRAY_SIZE(links); i++) {
		links[i] = bcc_runner_attach(skel_obj, &cfg->specs[i]);
		if (links[i]) {
			attached++;
			continue;
		}
		fprintf(stderr, "跳过探针 %s/%s: %s\n", cfg->specs[i].prog,
			cfg->specs[i].target, strerror(errno));
	}
	if (attached == 0 && cfg->nspecs > 0) {
		fprintf(stderr, "没有任何探针挂载成功\n");
		goto cleanup;
	}

	if (cfg->use_perf) {
		events_map = bpf_object__find_map_by_name(skel_obj, "events");
		if (!events_map) {
			fprintf(stderr, "缺少 events perf map\n");
			goto cleanup;
		}
		pb = perf_buffer__new(bpf_map__fd(events_map), 64,
				      bcc_runner_sample_cb, bcc_runner_lost_cb,
				      cfg, NULL);
		if (!pb) {
			fprintf(stderr, "创建 perf buffer 失败: %d\n", errno);
			goto cleanup;
		}
		printf("已挂载 %d 个探针，按 Ctrl-C 退出。\n", attached);
		while (!bcc_stopping) {
			err = bcc_perf_poll(pb, 200);
			if (err < 0) {
				fprintf(stderr, "perf buffer 轮询失败: %d\n",
					err);
				goto cleanup;
			}
		}
	} else {
		printf("已挂载 %d 个探针，每 %d 秒输出一次快照，按 Ctrl-C 退出。\n",
		       attached, interval);
		while (!bcc_stopping) {
			struct timespec delay = { .tv_sec = interval };

			if (cfg->snapshot && cfg->snapshot(skel_obj,
							   cfg->print_ctx) < 0) {
				fprintf(stderr, "读取快照失败\n");
				goto cleanup;
			}
			nanosleep(&delay, NULL);
		}
	}

	if (cfg->loss.lost)
		printf("累计丢失事件: %llu\n", cfg->loss.lost);
	ret = 0;

cleanup:
	if (pb)
		perf_buffer__free(pb);
	for (i = 0; i < (int)ARRAY_SIZE(links); i++) {
		if (links[i])
			bpf_link__destroy(links[i]);
	}
	destroy(skel);
	return ret;
}

/*
 * 生成工具 main 的宏。工具需要先定义 <tool>_bpf__open_opts 与
 * <tool>_bpf__load / destroy（由 bpftool skeleton 提供），再调用本宏，
 * 即可获得完整的参数解析与生命周期管理。
 */
#define BCC_TOOL_MAIN(tool, cfg_ptr)					     \
	static int tool##_runner_load(void *skel)				     \
	{									     \
		return tool##_bpf__load((struct tool##_bpf *)skel);		     \
	}									     \
	static void tool##_runner_destroy(void *skel)				     \
	{									     \
		tool##_bpf__destroy((struct tool##_bpf *)skel);			     \
	}									     \
	int main(int argc, char **argv)						     \
	{									     \
		struct tool##_bpf *skel;					     \
		LIBBPF_OPTS(bpf_object_open_opts, opts);				     \
		int ret;							     \
										     \
		libbpf_set_print(bcc_libbpf_print);					     \
		/* 在打开 skeleton 之前提取 --btf，确保 CO-RE 使用指定的目标 BTF。 */	     \
		for (int i = 1; i + 1 < argc; i++) {				     \
			if (!strcmp(argv[i], "-b") || !strcmp(argv[i], "--btf"))	     \
				opts.btf_custom_path = argv[i + 1];			     \
		}								     \
		skel = tool##_bpf__open_opts(&opts);				     \
		if (!skel) {							     \
			fprintf(stderr, "打开 skeleton 失败\n");			     \
			return 1;						     \
		}								     \
		ret = bcc_runner_exec(argc, argv, skel->obj,			     \
				      tool##_runner_load, tool##_runner_destroy,   \
				      skel, (cfg_ptr));				     \
		return ret;							     \
	}

#ifdef __cplusplus
}
#endif

#endif /* __BCC_TOOL_RUNNER_H__ */
