// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * netqtop 的用户态程序，格式与 memleak.c 一致。
 * BPF 程序在同名的 .bpf.c 文件中，这里只负责参数解析、加载、
 * 挂载、阻塞等待与资源释放，核心逻辑复用 bcc_tool_runner.h。
 */
/*
 * 用户态端：使用 bcc_tool_runner.h 完成参数解析、skeleton 加载、探针挂载、
 * 阻塞等待与资源释放；本工具只声明自身的挂载点与描述。
 */
#include "bcc_tool_runner.h"
#include "netqtop.skel.h"

/*
 * netqtop 的探针挂载描述，字段含义见 bcc_tool_runner.h。
 * BPF 侧使用 SEC("kprobe")，因此这里必须用 kprobe 挂载；原先用
 * tracepoint 类型挂载会造成 BPF link 创建返回 -EINVAL。arm64 内核
 * 导出了 netif_receive_skb 符号，可直接作为探针目标。
 */
static struct bcc_attach_spec netqtop_specs[] = {
	{
		.kind = BCC_ATTACH_KPROBE,
		.prog = "netqtop_probe",
		.target = "netif_receive_skb",
		.provider = NULL,
		.path = NULL,
		.pid = -1,
	},
};

/* netqtop 的工具配置：使用 perf buffer 消费事件。 */
static struct bcc_runner_cfg netqtop_cfg = {
	.name = "netqtop",
	.description = "按网卡队列统计收发包",
	.specs = netqtop_specs,
	.nspecs = 1,
	.print_event = bcc_runner_print_event,
	.print_ctx = NULL,
	.snapshot = NULL,
	.interval_sec = 1,
	.use_perf = 1,
};

BCC_TOOL_MAIN(netqtop, &netqtop_cfg)
