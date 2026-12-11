// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * biolatpcts 的用户态程序，格式与 memleak.c 一致。
 * BPF 程序在同名的 .bpf.c 文件中，这里只负责参数解析、加载、
 * 挂载、阻塞等待与资源释放，核心逻辑复用 bcc_tool_runner.h。
 */
/*
 * 用户态端：使用 bcc_tool_runner.h 完成参数解析、skeleton 加载、探针挂载、
 * 阻塞等待与资源释放；本工具只声明自身的挂载点与描述。
 */
#include "bcc_tool_runner.h"
#include "biolatpcts.skel.h"

/*
 * biolatpcts 的探针挂载描述，字段含义见 bcc_tool_runner.h。
 * 设备内核提供 block:block_rq_complete tracepoint，但不提供同名 raw
 * tracepoint；用户态 attach 类型与 BPF 段名同步为普通 tracepoint。
 */
static struct bcc_attach_spec biolatpcts_specs[] = {
	{
		.kind = BCC_ATTACH_TRACEPOINT,
		.prog = "biolatpcts_probe",
		.target = "block_rq_complete",
		.provider = "block",
		.path = NULL,
		.pid = -1,
	},
};

/* biolatpcts 的工具配置：使用 perf buffer 消费事件。 */
static struct bcc_runner_cfg biolatpcts_cfg = {
	.name = "biolatpcts",
	.description = "块 IO 延迟百分位",
	.specs = biolatpcts_specs,
	.nspecs = 1,
	.print_event = bcc_runner_print_event,
	.print_ctx = NULL,
	.snapshot = NULL,
	.interval_sec = 1,
	.use_perf = 1,
};

BCC_TOOL_MAIN(biolatpcts, &biolatpcts_cfg)
