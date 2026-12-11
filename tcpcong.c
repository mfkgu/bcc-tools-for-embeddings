// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * tcpcong 的用户态程序，格式与 memleak.c 一致。
 * BPF 程序在同名的 .bpf.c 文件中，这里只负责参数解析、加载、
 * 挂载、阻塞等待与资源释放，核心逻辑复用 bcc_tool_runner.h。
 */
/*
 * 用户态端：使用 bcc_tool_runner.h 完成参数解析、skeleton 加载、探针挂载、
 * 阻塞等待与资源释放；本工具只声明自身的挂载点与描述。
 */
#include "bcc_tool_runner.h"
#include "tcpcong.skel.h"

/*
 * tcpcong 的探针挂载描述，字段含义见 bcc_tool_runner.h。
 * BCC 优先使用 tcp:tcp_cong_state_set tracepoint；这里修正原先误写的 tcp_set_state。
 */
static struct bcc_attach_spec tcpcong_specs[] = {
	{
		.kind = BCC_ATTACH_TRACEPOINT,
		.prog = "tcpcong_probe",
		.target = "tcp_cong_state_set",
		.provider = "tcp",
		.path = NULL,
		.pid = -1,
	},
};

/* tcpcong 的工具配置：使用 perf buffer 消费事件。 */
static struct bcc_runner_cfg tcpcong_cfg = {
	.name = "tcpcong",
	.description = "TCP 拥塞控制状态变化",
	.specs = tcpcong_specs,
	.nspecs = 1,
	.print_event = bcc_runner_print_event,
	.print_ctx = NULL,
	.snapshot = NULL,
	.interval_sec = 1,
	.use_perf = 1,
};

BCC_TOOL_MAIN(tcpcong, &tcpcong_cfg)
