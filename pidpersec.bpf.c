// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * pidpersec 工具的 BPF 程序：统计每秒新建进程数量。
 *
 * 与原 BCC 版本相同，程序挂在 sched_fork 入口，用原子自增更新单元素
 * ARRAY map；用户态每秒读取并清零，得到该秒内的进程创建数。
 * cfg map 供运行器写入 PID 过滤值，events map 在本工具中不使用。
 */
#include "vmlinux.h"
#include <bpf/bpf_helpers.h>

#include "../bcc_tools_common.bpf.h"

char LICENSE[] SEC("license") = "Dual BSD/GPL";

/*
 * 用户态与 BPF 侧共享的运行配置。key 0 的 value 为目标 PID，0 表示不过滤。
 */
struct {
	__uint(type, BPF_MAP_TYPE_ARRAY);
	__uint(max_entries, 1);
	__type(key, __u32);
	__type(value, __u32);
} cfg SEC(".maps");

/*
 * 进程创建计数器。使用 ARRAY 而非 HASH，避免用户态遍历；更新使用
 * __sync_fetch_and_add 保证多核并发下计数准确。
 */
struct {
	__uint(type, BPF_MAP_TYPE_ARRAY);
	__uint(max_entries, 1);
	__type(key, __u32);
	__type(value, __u64);
} counts SEC(".maps");

/*
 * sched_fork 入口探针：每次进程创建自增计数。
 * ctx 为 kprobe 上下文，本程序不需要读取参数，因此显式忽略。
 */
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
