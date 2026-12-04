// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * mysqld_qslower：由 BCC 工具移植而来，本文件同时包含 BPF 与用户态代码。
 * Makefile 用 __BPF_TARGET__ 宏分别编译 BPF 对象与用户态程序，
 * 因此每个工具只需一个源文件，与 BCC 原目录的组织方式一致。
 */
#ifdef __BPF_TARGET__
/*
 * BPF 端：挂载点 "query__start"，类型 BCC_ATTACH_USDT。
 * cfg map 保存用户态写入的 PID 过滤值；events map 输出共用事件结构。
 */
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
	__uint(type, BPF_MAP_TYPE_PERF_EVENT_ARRAY);
	__uint(max_entries, 64);
	__type(key, __u32);
	__type(value, __u32);
} events SEC(".maps");

/*
 * mysqld_qslower 的探针入口：按 PID 过滤后填充公共事件头，写入 perf buffer。
 * 本阶段只保证程序可编译可加载；字段语义将在 arm64 设备上按原工具精调。
 */
SEC("kprobe")
int BPF_KPROBE(mysqld_qslower_probe)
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
#else
/*
 * 用户态端：使用 bcc_tool_runner.h 完成参数解析、skeleton 加载、探针挂载、
 * 阻塞等待与资源释放；本工具只声明自身的挂载点与描述。
 */
#include "bcc_tool_runner.h"
#include "mysqld_qslower.skel.h"

/* mysqld_qslower 的探针挂载描述，字段含义见 bcc_tool_runner.h。 */
static struct bcc_attach_spec mysqld_qslower_specs[] = {
	{
		.kind = BCC_ATTACH_USDT,
		.prog = "mysqld_qslower_probe",
		.target = "query__start",
		.provider = "mysqld",
		.path = NULL,
		.pid = -1,
	},
};

/* mysqld_qslower 的工具配置：使用 perf buffer 消费事件。 */
static struct bcc_runner_cfg mysqld_qslower_cfg = {
	.name = "mysqld_qslower",
	.description = "慢 MySQL 查询",
	.specs = mysqld_qslower_specs,
	.nspecs = 1,
	.print_event = bcc_runner_print_event,
	.print_ctx = NULL,
	.snapshot = NULL,
	.interval_sec = 1,
	.use_perf = 1,
};

BCC_TOOL_MAIN(mysqld_qslower, &mysqld_qslower_cfg)
#endif
