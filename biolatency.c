// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * biolatency 的用户态程序，格式与 memleak.c 一致。
 * BPF 程序在同名的 .bpf.c 文件中，这里只负责参数解析、加载、
 * 挂载、阻塞等待与资源释放，核心逻辑复用 bcc_tool_runner.h。
 */
/*
 * 用户态端：使用 bcc_tool_runner.h 完成参数解析、skeleton 加载、探针挂载、
 * 阻塞等待与资源释放；本工具只声明自身的挂载点与描述。
 */
#include "bcc_tool_runner.h"
#include "biolatency.skel.h"

/*
 * biolatency 的探针挂载描述，字段含义见 bcc_tool_runner.h。
 * BCC 使用 block:block_rq_issue tracepoint 作为块请求入口；这里固定同一 tracepoint，BPF 段同步为 tracepoint。
 */
static struct bcc_attach_spec biolatency_specs[] = {
	{
		.kind = BCC_ATTACH_TRACEPOINT,
		.prog = "biolatency_probe",
		.target = "block_rq_issue",
		.provider = "block",
		.path = NULL,
		.pid = -1,
	},
};

/* biolatency 的工具配置：使用 perf buffer 消费事件。 */
static struct bcc_runner_cfg biolatency_cfg = {
	.name = "biolatency",
	.description = "块设备 IO 延迟直方图",
	.specs = biolatency_specs,
	.nspecs = 1,
	.print_event = bcc_runner_print_event,
	.print_ctx = NULL,
	.snapshot = NULL,
	.interval_sec = 1,
	.use_perf = 1,
};

BCC_TOOL_MAIN(biolatency, &biolatency_cfg)
