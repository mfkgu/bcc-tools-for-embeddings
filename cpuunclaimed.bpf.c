// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * cpuunclaimed 的 BPF 程序，格式与 memleak.bpf.c 一致。
 * 包含该工具自己的 map 定义与探针入口，事件输出使用
 * bcc_tools_common.bpf.h 中的公共辅助函数。
 */
/*
 * BPF 端：挂载点 "finish_task_switch.isra.0"，类型 BCC_ATTACH_KPROBE。
 * 目标内核未导出未加后缀的 finish_task_switch，沿用 runqlat 的 fallback 符号名。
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
 * cpuunclaimed 的探针入口：按 PID 过滤后填充公共事件头，写入 perf buffer。
 * 本阶段只保证程序可编译可加载；字段语义将在 arm64 设备上按原工具精调。
 */
SEC("kprobe")
int BPF_KPROBE(cpuunclaimed_probe)
{
	struct bcc_tool_event event = {};

	if (!bcc_cfg_pid_allowed(&cfg))
		return 0;
	bcc_fill_header(&event.header, 0);
	event.a = bcc_current_tid();
	bpf_probe_read_str(event.s1, sizeof(event.s1),
			   (void *)(long)PT_REGS_PARM1(ctx));
	(void)bcc_emit(ctx, &events, &event, sizeof(event));
	return 0;
}
