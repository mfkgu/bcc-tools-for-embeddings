// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * execsnoop 的用户态程序，格式与 memleak.c 一致。
 * BPF 程序在同名的 .bpf.c 文件中，这里只负责参数解析、加载、
 * 挂载、阻塞等待与资源释放，核心逻辑复用 bcc_tool_runner.h。
 */
/*
 * 用户态端：使用 bcc_tool_runner.h 完成参数解析、skeleton 加载、探针挂载、
 * 阻塞等待与资源释放；本工具只声明自身的挂载点与描述。
 */
#include "bcc_tool_runner.h"
#include "execsnoop.skel.h"

/*
 * execve 的内核符号名随架构不同而不同：arm64 使用 __arm64_sys_execve，
 * x86_64 使用 __x64_sys_execve；其它架构保留 BCC 原始的 execve 名称。
 * 若写死 execve，arm64 内核会因找不到 kprobe 符号而挂载失败。
 */
#if defined(__aarch64__)
#define EXECSNOOP_EXECVE_KPROBE "__arm64_sys_execve"
#elif defined(__x86_64__)
#define EXECSNOOP_EXECVE_KPROBE "__x64_sys_execve"
#else
#define EXECSNOOP_EXECVE_KPROBE "execve"
#endif

/* execsnoop 的探针挂载描述，字段含义见 bcc_tool_runner.h。 */
static struct bcc_attach_spec execsnoop_specs[] = {
	{
		.kind = BCC_ATTACH_KPROBE,
		.prog = "execsnoop_probe",
		.target = EXECSNOOP_EXECVE_KPROBE,
		.provider = NULL,
		.path = NULL,
		.pid = -1,
	},
};

/* execsnoop 的工具配置：使用 perf buffer 消费事件。 */
static struct bcc_runner_cfg execsnoop_cfg = {
	.name = "execsnoop",
	.description = "跟踪 execve 系列调用并打印执行参数",
	.specs = execsnoop_specs,
	.nspecs = 1,
	.print_event = bcc_runner_print_event,
	.print_ctx = NULL,
	.snapshot = NULL,
	.interval_sec = 1,
	.use_perf = 1,
};

BCC_TOOL_MAIN(execsnoop, &execsnoop_cfg)
