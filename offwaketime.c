// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * offwaketime 的用户态程序，格式与 memleak.c 一致。
 * BPF 程序在同名的 .bpf.c 文件中，这里只负责参数解析、加载、
 * 挂载、阻塞等待与资源释放，核心逻辑复用 bcc_tool_runner.h。
 */
/*
 * 用户态端：使用 bcc_tool_runner.h 完成参数解析、skeleton 加载、探针挂载、
 * 阻塞等待与资源释放；本工具只声明自身的挂载点与描述。
 */
#include "bcc_tool_runner.h"
#include "offwaketime.skel.h"

/*
 * offwaketime 的探针挂载描述，字段含义见 bcc_tool_runner.h。
 * BCC 原工具只有 kprobe（try_to_wake_up 与 finish_task_switch/schedule），没有 tracepoint；这里保留 kprobe 以贴近原语义。
 */
static struct bcc_attach_spec offwaketime_specs[] = {
	{
		.kind = BCC_ATTACH_KPROBE,
		.prog = "offwaketime_probe",
		.target = "try_to_wake_up",
		.provider = NULL,
		.path = NULL,
		.pid = -1,
	},
	{
		.kind = BCC_ATTACH_KPROBE,
		.prog = "offwaketime_probe",
		.target = "schedule",
		.provider = NULL,
		.path = NULL,
		.pid = -1,
	},
};

/* offwaketime 的工具配置：使用 perf buffer 消费事件。 */
static struct bcc_runner_cfg offwaketime_cfg = {
	.name = "offwaketime",
	.description = "唤醒延迟与 off-CPU 时间",
	.specs = offwaketime_specs,
	.nspecs = 2,
	.print_event = bcc_runner_print_event,
	.print_ctx = NULL,
	.snapshot = NULL,
	.interval_sec = 1,
	.use_perf = 1,
};

BCC_TOOL_MAIN(offwaketime, &offwaketime_cfg)
