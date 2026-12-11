// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * drsnoop 的 BPF 程序，格式与 memleak.bpf.c 一致。
 * 包含该工具自己的 map 定义与探针入口，事件输出使用
 * bcc_tools_common.bpf.h 中的公共辅助函数。
 */
/*
 * BPF 端：挂载点 "vmscan_mm_vmscan_direct_reclaim_begin"，类型 BCC_ATTACH_TRACEPOINT。
 * cfg map 保存用户态写入的 PID 过滤值；events map 输出共用事件结构。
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
	__uint(type, BPF_MAP_TYPE_PERF_EVENT_ARRAY);
	__uint(max_entries, 64);
	__type(key, __u32);
	__type(value, __u32);
} events SEC(".maps");

/*
 * drsnoop 的探针入口：按 PID 过滤后填充公共事件头，写入 perf buffer。
 * 本阶段只保证程序可编译可加载；字段语义将在 arm64 设备上按原工具精调。
 */
/*
 * drsnoop 的探针入口：按 PID 过滤后填充公共事件头，写入 perf buffer。
 * 挂载方式为 静态 tracepoint vmscan:mm_vmscan_direct_reclaim_begin，因此 BPF 段名必须写成 "tracepoint/vmscan/mm_vmscan_direct_reclaim_begin"，
 * 用户态 attach 类型也同步匹配，避免程序类型与挂载方式不一致。
 * 当前骨架不解析 tracepoint/kprobe 负载，只保证挂载、过滤、事件输出
 * 与阻塞退出；字段语义按 BCC 原工具精调前保持通用。
 */
SEC("tracepoint/vmscan/mm_vmscan_direct_reclaim_begin")
int BPF_PROG(drsnoop_probe)
{
	struct bcc_tool_event event = {};

	if (!bcc_cfg_pid_allowed(&cfg))
		return 0;
	bcc_fill_header(&event.header, 0);
	event.a = bcc_current_tid();
	/* 当前只输出通用事件头，负载字段后续按 BCC 原工具逐项补齐。 */
	(void)bcc_emit(ctx, &events, &event, sizeof(event));
	return 0;
}
