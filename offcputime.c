// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * offcputime 的用户态程序，格式与 memleak.c 一致。
 * BPF 程序在同名的 .bpf.c 文件中，这里只负责参数解析、加载、
 * 挂载、阻塞等待与资源释放，核心逻辑复用 bcc_tool_runner.h。
 */
/*
 * 用户态端：使用 bcc_tool_runner.h 完成参数解析、skeleton 加载、探针挂载、
 * 阻塞等待与资源释放；本工具只声明自身的挂载点与描述。
 */
#include "bcc_tool_runner.h"
#include "offcputime.skel.h"

/*
 * offcputime 的探针挂载描述，字段含义见 bcc_tool_runner.h。
 * 目标内核把 finish_task_switch 内联为 finish_task_switch.isra.0，未导出
 * 原始符号；这里沿用 runqlat 已验证的 kprobe fallback 名称。
 */
static struct bcc_attach_spec offcputime_specs[] = {
	{
		.kind = BCC_ATTACH_KPROBE,
		.prog = "offcputime_probe",
		.target = "finish_task_switch.isra.0",
		.provider = NULL,
		.path = NULL,
		.pid = -1,
	},
};

/* offcputime 的工具配置：使用 perf buffer 消费事件。 */
static struct bcc_runner_cfg offcputime_cfg = {
	.name = "offcputime",
	.description = "进程脱离 CPU 的时间统计",
	.specs = offcputime_specs,
	.nspecs = 1,
	.print_event = bcc_runner_print_event,
	.print_ctx = NULL,
	.snapshot = NULL,
	.interval_sec = 1,
	.use_perf = 1,
};

BCC_TOOL_MAIN(offcputime, &offcputime_cfg)
