// SPDX-License-Identifier: (LGPL-2.1 OR BSD-2-Clause)
/*
 * 101 个工具共用的用户态模板。
 *
 * 构建系统为每个工具名定义 TOOL_<name>，由 bcc_tools_config.h 选择工具描述
 * 与挂载点，最终编译出独立的工具可执行文件。参数解析、skeleton 加载、
 * 探针挂载、阻塞等待与资源释放由 bcc_tool_runner.h 统一提供。
 */
#include "bcc_tool_runner.h"
#include "bcc_tools_config.h"
#include "bcc_generic_tool.skel.h"

/*
 * 本工具唯一的探针挂载描述。prog 对应 bcc_generic_tool.bpf.c 中的
 * generic_probe；其余字段由编译期配置宏提供。
 */
static struct bcc_attach_spec generic_specs[] = {
	{
		.kind = TOOL_KIND,
		.prog = "generic_probe",
		.target = TOOL_TARGET,
		.provider = TOOL_PROVIDER,
		.path = TOOL_PATH,
		.pid = -1,
	},
};

/*
 * 工具运行配置：使用 perf buffer 消费事件，默认打印函数输出共用事件字段。
 */
static struct bcc_runner_cfg generic_cfg = {
	.name = "bcc-generic-tool",
	.description = TOOL_DESC,
	.specs = generic_specs,
	.nspecs = 1,
	.print_event = bcc_runner_print_event,
	.print_ctx = NULL,
	.snapshot = NULL,
	.interval_sec = 1,
	.use_perf = 1,
};

BCC_TOOL_MAIN(bcc_generic_tool, &generic_cfg)
