// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * 公共 BPF 头的编译测试程序。
 *
 * 该程序不用于实际工具，只验证公共头能在 clang BPF target 下编译：
 * 事件结构以 bcc_event_header 为首成员，辅助函数能填充头部并通过
 * perf event array 输出事件。clang 会把未使用的程序保留在 ELF 中，
 * 因此可以用 bpftool 检查生成的对象文件。
 */
#include "vmlinux.h"
#include <bpf/bpf_helpers.h>

#include "../bcc_tools_common.bpf.h"

char LICENSE[] SEC("license") = "Dual BSD/GPL";

/*
 * 测试事件结构：公共头后面附加一个 64 位参数。
 * 用户态可用 bcc_event_header 统一解析前 28 字节。
 */
struct bcc_test_event {
	struct bcc_event_header header;
	__u64 value;
};

/*
 * perf 事件输出 map：容量 64 足够编译测试使用。
 */
struct {
	__uint(type, BPF_MAP_TYPE_PERF_EVENT_ARRAY);
	__uint(max_entries, 64);
	__type(key, __u32);
	__type(value, __u32);
} events SEC(".maps");

/*
 * 测试用 kprobe：构造事件并写入 perf buffer。
 * filter_pid 为 0 表示不过滤，非零时只输出指定进程。
 * ctx 是 kprobe 上下文，本测试不使用它，仅传给输出辅助函数。
 */
SEC("kprobe")
int BPF_KPROBE(bcc_common_test_probe)
{
	struct bcc_test_event event = {};

	if (!bcc_pid_allowed(0))
		return 0;
	bcc_fill_header(&event.header, 0);
	event.value = 1;
	(void)bcc_emit(ctx, &events, &event, sizeof(event));
	return 0;
}
