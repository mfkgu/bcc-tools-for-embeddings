// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * pidpersec：每秒统计新建进程数量。
 *
 * 与其他工具一样，本文件同时包含 BPF 与用户态代码，由 Makefile 以
 * __BPF_TARGET__ 宏分别编译两次。BPF 侧在 sched_fork 入口原子自增；
 * 用户态每秒读取并清零计数器，输出与 BCC 原工具一致的快照行。
 */
#ifdef __BPF_TARGET__
#include "vmlinux.h"
#include <bpf/bpf_helpers.h>
#include "../bcc_tools_common.bpf.h"

char LICENSE[] SEC("license") = "Dual BSD/GPL";

struct {
	__uint(type, BPF_MAP_TYPE_ARRAY);
	__uint(max_entries, 1);
	__type(key, __u32);
	__type(value, __u32);
} cfg SEC(".maps");

struct {
	__uint(type, BPF_MAP_TYPE_ARRAY);
	__uint(max_entries, 1);
	__type(key, __u32);
	__type(value, __u64);
} counts SEC(".maps");

SEC("kprobe")
int BPF_KPROBE(pidpersec_fork)
{
	__u32 key = 0;
	__u64 *count;

	if (!bcc_cfg_pid_allowed(&cfg))
		return 0;
	count = bpf_map_lookup_elem(&counts, &key);
	if (count)
		__sync_fetch_and_add(count, 1);
	return 0;
}
#else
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
#endif
