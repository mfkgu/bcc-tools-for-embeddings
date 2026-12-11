// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * runqlat 的用户态程序，格式与 memleak.c 一致。
 * BPF 程序在同名的 .bpf.c 文件中，这里只负责参数解析、加载、
 * 挂载、阻塞等待与资源释放，核心逻辑复用 bcc_tool_runner.h。
 */
/*
 * 用户态端：使用 bcc_tool_runner.h 完成参数解析、skeleton 加载、探针挂载、
 * 阻塞等待与资源释放；本工具只声明自身的挂载点与描述。
 */
#include "bcc_tool_runner.h"
#include "runqlat.skel.h"

/*
 * runqlat 的探针挂载描述，字段含义见 bcc_tool_runner.h。
 *
 * BCC 原工具在不支持 raw tracepoint 时走 kprobe fallback，挂载
 * ttwu_do_wakeup、wake_up_new_task 和 finish_task_switch。这里沿用该路径：
 * 目标内核 6.6.23 已把 ttwu_do_wakeup 内联，因此用仍导出的 try_to_wake_up
 * 作为唤醒侧探针；finish_task_switch 在该内核上带 .isra.0 后缀，必须写
 * /proc/kallsyms 中的确切符号名。三个挂载点共用同一个 BPF 程序骨架，
 * 由 bcc_runner_exec() 逐个创建 link，任一挂载成功即可继续运行。
 */
static struct bcc_attach_spec runqlat_specs[] = {
	{
		.kind = BCC_ATTACH_KPROBE,
		.prog = "runqlat_probe",
		.target = "try_to_wake_up",
		.provider = NULL,
		.path = NULL,
		.pid = -1,
	},
	{
		.kind = BCC_ATTACH_KPROBE,
		.prog = "runqlat_probe",
		.target = "wake_up_new_task",
		.provider = NULL,
		.path = NULL,
		.pid = -1,
	},
	{
		.kind = BCC_ATTACH_KPROBE,
		.prog = "runqlat_probe",
		.target = "finish_task_switch.isra.0",
		.provider = NULL,
		.path = NULL,
		.pid = -1,
	},
};

/* runqlat 的工具配置：使用 perf buffer 消费事件。 */
static struct bcc_runner_cfg runqlat_cfg = {
	.name = "runqlat",
	.description = "运行队列等待延迟",
	.specs = runqlat_specs,
	.nspecs = 3,
	.print_event = bcc_runner_print_event,
	.print_ctx = NULL,
	.snapshot = NULL,
	.interval_sec = 1,
	.use_perf = 1,
};

BCC_TOOL_MAIN(runqlat, &runqlat_cfg)
