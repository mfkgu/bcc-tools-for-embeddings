// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * drsnoop 的用户态程序，格式与 memleak.c 一致。
 * BPF 程序在同名的 .bpf.c 文件中，这里只负责参数解析、加载、
 * 挂载、阻塞等待与资源释放，核心逻辑复用 bcc_tool_runner.h。
 */
/*
 * 用户态端：使用 bcc_tool_runner.h 完成参数解析、skeleton 加载、探针挂载、
 * 阻塞等待与资源释放；本工具只声明自身的挂载点与描述。
 */
#include "bcc_tool_runner.h"
#include "drsnoop.skel.h"

/*
 * drsnoop 的探针挂载描述，字段含义见 bcc_tool_runner.h。
 * BCC 使用 vmscan:mm_vmscan_direct_reclaim_begin/end tracepoint；这里先用 begin 事件验证挂载，BPF 段同步为 tracepoint。
 */
static struct bcc_attach_spec drsnoop_specs[] = {
	{
		.kind = BCC_ATTACH_TRACEPOINT,
		.prog = "drsnoop_probe",
		.target = "mm_vmscan_direct_reclaim_begin",
		.provider = "vmscan",
		.path = NULL,
		.pid = -1,
	},
};

/* drsnoop 的工具配置：使用 perf buffer 消费事件。 */
static struct bcc_runner_cfg drsnoop_cfg = {
	.name = "drsnoop",
	.description = "统计直接内存回收延迟",
	.specs = drsnoop_specs,
	.nspecs = 1,
	.print_event = bcc_runner_print_event,
	.print_ctx = NULL,
	.snapshot = NULL,
	.interval_sec = 1,
	.use_perf = 1,
};

BCC_TOOL_MAIN(drsnoop, &drsnoop_cfg)
