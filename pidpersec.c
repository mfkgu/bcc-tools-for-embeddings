// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * pidpersec 的用户态程序，格式与 memleak.c 一致。
 * BPF 程序在同名的 .bpf.c 文件中，这里只负责参数解析、加载、
 * 挂载、阻塞等待与资源释放，核心逻辑复用 bcc_tool_runner.h。
 */
#include "bcc_tool_runner.h"
#include "pidpersec.skel.h"

/* 读取并清空进程创建计数器，输出单行快照；ctx 未使用。 */
static int pidpersec_snapshot(struct bpf_object *obj, void *ctx)
{
	struct bpf_map *map = bpf_object__find_map_by_name(obj, "counts");
	time_t now = time(NULL);
	struct tm *tm = localtime(&now);
	char stamp[32];
	__u32 key = 0;
	__u64 count = 0, zero = 0;
	int fd;

	(void)ctx;
	if (!map)
		return -1;
	fd = bpf_map__fd(map);
	if (bpf_map_lookup_elem(fd, &key, &count) < 0)
		return -1;
	bpf_map_update_elem(fd, &key, &zero, BPF_ANY);
	if (tm && strftime(stamp, sizeof(stamp), "%H:%M:%S", tm) > 0)
		printf("%s: PIDs/sec: %llu\n", stamp, (unsigned long long)count);
	else
		printf("PIDs/sec: %llu\n", (unsigned long long)count);
	fflush(stdout);
	return 0;
}

static struct bcc_attach_spec pidpersec_specs[] = {
	{ BCC_ATTACH_KPROBE, "pidpersec_fork", "sched_fork", NULL, NULL, -1 },
};

static struct bcc_runner_cfg pidpersec_cfg = {
	.name = "pidpersec",
	.description = "每秒统计新建进程数量",
	.specs = pidpersec_specs,
	.nspecs = 1,
	.print_event = NULL,
	.print_ctx = NULL,
	.snapshot = pidpersec_snapshot,
	.interval_sec = 1,
	.use_perf = 0,
};

BCC_TOOL_MAIN(pidpersec, &pidpersec_cfg)
