// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * runqlat 的 BPF 程序，格式与 memleak.bpf.c 一致。
 * 包含该工具自己的 map 定义与探针入口，事件输出使用
 * bcc_tools_common.bpf.h 中的公共辅助函数。
 */
/*
 * BPF 端：挂载点 "sched_switch"，类型 BCC_ATTACH_TRACEPOINT。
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
 * runqlat 的探针入口：按 PID 过滤后填充公共事件头，写入 perf buffer。
 * 用户态把同一个程序挂到 try_to_wake_up、wake_up_new_task 和
 * finish_task_switch.isra.0 三个 kprobe 上，因此这里不区分具体挂载点；
 * 本阶段只保证程序可编译可加载，字段语义仍按通用骨架处理，后续再按
 * BCC 原工具的入队/出队时间戳逻辑精调。
 */
SEC("kprobe")
int BPF_KPROBE(runqlat_probe)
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
