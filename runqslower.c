// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * runqslower 的用户态程序，格式与 memleak.c 一致。
 * BPF 程序在同名的 .bpf.c 文件中，这里只负责参数解析、加载、
 * 挂载、阻塞等待与资源释放，核心逻辑复用 bcc_tool_runner.h。
 */
/*
 * 用户态端：使用 bcc_tool_runner.h 完成参数解析、skeleton 加载、探针挂载、
 * 阻塞等待与资源释放；本工具只声明自身的挂载点与描述。
 */
#include "bcc_tool_runner.h"
#include "runqslower.skel.h"

/*
 * runqslower 的探针挂载描述，字段含义见 bcc_tool_runner.h。
 * BCC 在支持 raw tracepoint 时使用 RAW_TRACEPOINT_PROBE(sched_wakeup/sched_wakeup_new/sched_switch)；这里用 sched_wakeup 验证 raw tracepoint 路径。
 */
static struct bcc_attach_spec runqslower_specs[] = {
	{
		.kind = BCC_ATTACH_RAW_TRACEPOINT,
		.prog = "runqslower_probe",
		.target = "sched_wakeup",
		.provider = NULL,
		.path = NULL,
		.pid = -1,
	},
};

/* runqslower 的工具配置：使用 perf buffer 消费事件。 */
static struct bcc_runner_cfg runqslower_cfg = {
	.name = "runqslower",
	.description = "运行队列等待超过阈值的事件",
	.specs = runqslower_specs,
	.nspecs = 1,
	.print_event = bcc_runner_print_event,
	.print_ctx = NULL,
	.snapshot = NULL,
	.interval_sec = 1,
	.use_perf = 1,
};

BCC_TOOL_MAIN(runqslower, &runqslower_cfg)
