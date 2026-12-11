// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * readahead 的用户态程序，格式与 memleak.c 一致。
 * BPF 程序在同名的 .bpf.c 文件中，这里只负责参数解析、加载、
 * 挂载、阻塞等待与资源释放，核心逻辑复用 bcc_tool_runner.h。
 */
/*
 * 用户态端：使用 bcc_tool_runner.h 完成参数解析、skeleton 加载、探针挂载、
 * 阻塞等待与资源释放；本工具只声明自身的挂载点与描述。
 */
#include "bcc_tool_runner.h"
#include "readahead.skel.h"

/*
 * readahead 系统调用的内核符号名随架构不同而不同：arm64 使用
 * __arm64_sys_readahead，x86_64 使用 __x64_sys_readahead；其它架构保留
 * BCC 原始的 readahead。写死 readahead 会让 arm64 设备挂载失败。
 */
#if defined(__aarch64__)
#define READAHEAD_KPROBE "__arm64_sys_readahead"
#elif defined(__x86_64__)
#define READAHEAD_KPROBE "__x64_sys_readahead"
#else
#define READAHEAD_KPROBE "readahead"
#endif

/* readahead 的探针挂载描述，字段含义见 bcc_tool_runner.h。 */
static struct bcc_attach_spec readahead_specs[] = {
	{
		.kind = BCC_ATTACH_KPROBE,
		.prog = "readahead_probe",
		.target = READAHEAD_KPROBE,
		.provider = NULL,
		.path = NULL,
		.pid = -1,
	},
};

/* readahead 的工具配置：使用 perf buffer 消费事件。 */
static struct bcc_runner_cfg readahead_cfg = {
	.name = "readahead",
	.description = "统计预读页与页龄分布",
	.specs = readahead_specs,
	.nspecs = 1,
	.print_event = bcc_runner_print_event,
	.print_ctx = NULL,
	.snapshot = NULL,
	.interval_sec = 1,
	.use_perf = 1,
};

BCC_TOOL_MAIN(readahead, &readahead_cfg)
