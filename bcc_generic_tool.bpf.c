// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * 101 个工具共用的 BPF 程序模板。
 *
 * 构建系统为每个工具名定义 TOOL_<name> 后编译本文件，产出同名 BPF 对象与
 * skeleton。当前阶段的目标是让所有工具都具备可加载的程序骨架：读取用户态
 * cfg map 中的 PID 过滤值，填充公共事件头，并把工具特定字段写入 perf buffer。
 * 各工具的事件字段语义将在 arm64 设备运行时验证阶段按原 BCC 文档精调。
 *
 * 等待与输出策略：BPF 侧只做无阻塞的 map 更新与 perf 输出；用户侧由
 * bcc_tool_runner.h 使用 perf_buffer__poll 阻塞消费，不存在忙等循环。
 */
#include "vmlinux.h"
#include <bpf/bpf_helpers.h>

#include "../bcc_tools_common.bpf.h"

char LICENSE[] SEC("license") = "Dual BSD/GPL";

/*
 * 运行配置 map：key 0 的 value 为 0 表示不过滤 PID，非零表示只采集该进程。
 */
struct {
	__uint(type, BPF_MAP_TYPE_ARRAY);
	__uint(max_entries, 1);
	__type(key, __u32);
	__type(value, __u32);
} cfg SEC(".maps");

/*
 * 事件输出 map：每个 CPU 独立缓冲，避免跨核竞争。
 */
struct {
	__uint(type, BPF_MAP_TYPE_PERF_EVENT_ARRAY);
	__uint(max_entries, 64);
	__type(key, __u32);
	__type(value, __u32);
} events SEC(".maps");

/*
 * 通用探针程序：所有挂载类型共用同一段逻辑。
 * ctx 由挂载点提供，本程序不读取其字段，只把它传给 perf 输出辅助函数。
 * a 字段保存当前 TID，b 字段保留给工具后续扩展，s1 保存从用户态读取的
 * 一段字符串（例如文件名或命令参数），读取失败时保持为空。
 */
SEC("kprobe")
int BPF_KPROBE(generic_probe)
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
