// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * pidpersec 的 BPF 程序，格式与 memleak.bpf.c 一致。
 * 包含该工具自己的 map 定义与探针入口，事件输出使用
 * bcc_tools_common.bpf.h 中的公共辅助函数。
 */
#include "vmlinux.h"
#include <bpf/bpf_helpers.h>
#include "bcc_tools_common.bpf.h"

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
