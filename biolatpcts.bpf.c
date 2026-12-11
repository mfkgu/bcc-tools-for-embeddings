// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * biolatpcts 的 BPF 程序，格式与 memleak.bpf.c 一致。
 * 包含该工具自己的 map 定义与探针入口，事件输出使用
 * bcc_tools_common.bpf.h 中的公共辅助函数。
 */
/*
 * BPF 端：挂载点 "block_rq_complete"，类型 BCC_ATTACH_TRACEPOINT。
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
 * biolatpcts 的探针入口：按 PID 过滤后填充公共事件头，写入 perf buffer。
 * 挂载方式为静态 tracepoint block:block_rq_complete，因此 BPF 段名必须写成
 * "tracepoint/block/block_rq_complete"，用户态 attach 类型也同步匹配。
 * tracepoint 上下文不是 pt_regs，当前骨架不解析 tracepoint 参数，只保证
 * 挂载、过滤、事件输出与阻塞退出；字段语义按 BCC 原工具精调前保持通用。
 */
SEC("tracepoint/block/block_rq_complete")
int BPF_PROG(biolatpcts_probe)
{
	struct bcc_tool_event event = {};

	if (!bcc_cfg_pid_allowed(&cfg))
		return 0;
	bcc_fill_header(&event.header, 0);
	event.a = bcc_current_tid();
	/* tracepoint 上下文没有 pt_regs，当前阶段不解析参数字符串。 */
	(void)bcc_emit(ctx, &events, &event, sizeof(event));
	return 0;
}
