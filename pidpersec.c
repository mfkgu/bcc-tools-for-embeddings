// SPDX-License-Identifier: (LGPL-2.1 OR BSD-2-Clause)
/*
 * pidpersec：每秒打印新建进程数量。
 *
 * 用户态部分只实现“读取计数器并清零”的快照逻辑；参数解析、skeleton
 * 生命周期、信号退出与阻塞等待全部由 bcc_tool_runner.h 提供。
 */
#include <time.h>

#include "pidpersec.skel.h"
#include "bcc_tool_runner.h"

/*
 * 读取并清空进程创建计数器，输出与 BCC 原工具相同风格的单行快照。
 * obj 用于查找 counts map；ctx 未使用，显式忽略。
 * 返回 0 表示成功，非 0 表示 map 不存在或读取失败。
 */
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
		printf("%s: PIDs/sec: %llu\n", stamp,
		       (unsigned long long)count);
	else
		printf("PIDs/sec: %llu\n", (unsigned long long)count);
	fflush(stdout);
	return 0;
}

/* 本工具不使用 perf buffer，只需声明挂载点与快照回调。 */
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
