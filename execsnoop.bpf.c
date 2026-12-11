// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * execsnoop 的 BPF 程序，格式与 memleak.bpf.c 一致。
 * 包含该工具自己的 map 定义与探针入口，事件输出使用
 * bcc_tools_common.bpf.h 中的公共辅助函数。
 */
/*
 * BPF 端：逻辑挂载点为 execve，实际内核符号由用户态按架构解析，
 * 类型为 BCC_ATTACH_KPROBE。cfg map 保存用户态写入的 PID 过滤值；
 * events map 输出共用事件结构。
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
 * execsnoop 的探针入口：按 PID 过滤后填充公共事件头，写入 perf buffer。
 * arm64/x86_64 的 sys_execve 内核入口接收 struct pt_regs *，真正的 filename
 * 位于该 pt_regs 的第一个参数中；若直接把 kprobe 上下文的 PARM1 当字符串，
 * 读到的会是内层 pt_regs 的二进制内容。因此先取出内层 pt_regs，再用 helper
 * 读取其中的第一个寄存器值。verifier 会把从 kprobe 上下文取出的指针视为
 * 标量，直接解引用会被拒绝；bpf_probe_read_kernel 接受标量地址，且只读
 * 一个 8 字节值，不会像整体复制 pt_regs 那样超出 BPF 栈限制。
 */
SEC("kprobe")
int BPF_KPROBE(execsnoop_probe)
{
	struct bcc_tool_event event = {};
	const char *filename;
#if defined(__TARGET_ARCH_arm64) || defined(__TARGET_ARCH_x86)
	unsigned long arg0 = 0;
	struct pt_regs *syscall_regs =
		(struct pt_regs *)PT_REGS_PARM1(ctx);
#endif

	if (!bcc_cfg_pid_allowed(&cfg))
		return 0;
	bcc_fill_header(&event.header, 0);
	event.a = bcc_current_tid();
#if defined(__TARGET_ARCH_arm64) || defined(__TARGET_ARCH_x86)
	if (!syscall_regs)
		return 0;
#if defined(__TARGET_ARCH_arm64)
	/* arm64 的 regs[0] 位于 pt_regs 起始处，首 8 字节即 filename 指针。 */
	bpf_probe_read_kernel(&arg0, sizeof(arg0), (void *)syscall_regs);
#else
	/* x86_64 的 syscall 第一个参数保存在 pt_regs.rdi 中。 */
	bpf_probe_read_kernel(&arg0, sizeof(arg0),
			      (void *)((unsigned long)syscall_regs +
				       __builtin_offsetof(struct pt_regs, rdi)));
#endif
	filename = (const char *)arg0;
#else
	filename = (const char *)PT_REGS_PARM1(ctx);
#endif
	bpf_probe_read_user_str(event.s1, sizeof(event.s1), filename);
	(void)bcc_emit(ctx, &events, &event, sizeof(event));
	return 0;
}
