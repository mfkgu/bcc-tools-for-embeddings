// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * gethostlatency 的用户态程序，格式与 memleak.c 一致。
 * BPF 程序在同名的 .bpf.c 文件中，这里只负责参数解析、加载、
 * 挂载、阻塞等待与资源释放，核心逻辑复用 bcc_tool_runner.h。
 */
/*
 * 用户态端：使用 bcc_tool_runner.h 完成参数解析、skeleton 加载、探针挂载、
 * 阻塞等待与资源释放；本工具只声明自身的挂载点与描述。
 */
#include "bcc_tool_runner.h"
#include "gethostlatency.skel.h"

/* gethostlatency 的探针挂载描述，字段含义见 bcc_tool_runner.h。 */
static struct bcc_attach_spec gethostlatency_specs[] = {
	{
		.kind = BCC_ATTACH_UPROBE,
		.prog = "gethostlatency_probe",
		.target = "getaddrinfo",
		.provider = NULL,
		.path = "libc.so.6",
		.pid = -1,
	},
};

/* gethostlatency 的工具配置：使用 perf buffer 消费事件。 */
static struct bcc_runner_cfg gethostlatency_cfg = {
	.name = "gethostlatency",
	.description = "DNS 解析延迟",
	.specs = gethostlatency_specs,
	.nspecs = 1,
	.print_event = bcc_runner_print_event,
	.print_ctx = NULL,
	.snapshot = NULL,
	.interval_sec = 1,
	.use_perf = 1,
};

BCC_TOOL_MAIN(gethostlatency, &gethostlatency_cfg)
