/* SPDX-License-Identifier: (LGPL-2.1 OR BSD-2-Clause) */
/*
 * 公共用户态头文件的编译与基础行为测试。
 *
 * 该程序只调用不需要 root 权限的纯用户态辅助函数：参数解析、PID 过滤、
 * kallsyms 查询与 BTF 选项设置。它不创建任何 BPF 对象，也不进入等待循环，
 * 因此可直接在构建机上运行，用于验证公共头没有语法或链接错误。
 */
#include "../bcc_tools_common.h"

/*
 * 主函数：逐项触发公共辅助函数并用返回值做简单断言。
 * argc/argv 未使用，显式忽略以保持签名符合 C 运行时约定。
 * 返回 0 表示所有检查通过，返回 1 表示某项断言失败。
 */
int main(int argc, char **argv)
{
	unsigned int pids[4];
	int interval = 0, count;
	unsigned long long addr = 0;
	struct bpf_object_open_opts opts = {};

	(void)argc;
	(void)argv;

	/* 正常间隔与非法间隔都要被正确处理，避免 0 间隔造成忙等。 */
	if (bcc_parse_interval("2", &interval) != 0 || interval != 2)
		return 1;
	if (bcc_parse_interval("0", &interval) == 0)
		return 1;

	/* PID 列表解析与过滤：合法列表可解析，非法 token 必须被拒绝。 */
	count = bcc_parse_pid_list("123,456", pids, 4);
	if (count != 2 || pids[0] != 123 || pids[1] != 456)
		return 1;
	if (bcc_parse_pid_list("123,abc", pids, 4) == 0)
		return 1;
	if (!bcc_pid_in_list(456, "123,456") || bcc_pid_in_list(789, "123,456"))
		return 1;

	/*
	 * kallsyms 查询允许失败：普通用户或容器里地址可能不可见。
	 * 这里只验证函数调用不会崩溃，并把结果计入返回值判断之外。
	 */
	(void)bcc_kallsyms_lookup("do_sys_open", &addr);

	/* BTF 路径设置与信号安装不应产生副作用错误。 */
	bcc_set_btf_path(&opts, "/tmp/test.bpf.o");
	if (!opts.btf_custom_path)
		return 1;
	bcc_install_signals();

	return 0;
}
