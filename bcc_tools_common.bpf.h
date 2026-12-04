/* SPDX-License-Identifier: (LGPL-2.1 OR BSD-2-Clause) */
/*
 * 本文件是所有 libbpf 工具 BPF 程序共用的头，只包含 BPF 端可安全使用的
 * 结构与内联辅助函数。用户态端不要包含它，避免把 BPF 辅助函数声明带入
 * 交叉编译的用户态代码。
 *
 * 约定：各工具自己的事件结构必须以 struct bcc_event_header 作为第一个
 * 成员，这样用户态可以按统一方式读取 PID、时间戳与进程名，同时也能
 * 按工具特定结构解析后面的字段。
 */
#ifndef __BCC_TOOLS_COMMON_BPF_H__
#define __BCC_TOOLS_COMMON_BPF_H__

#include <bpf/bpf_helpers.h>
#include <bpf/bpf_tracing.h>

/*
 * 所有事件的公共头部。字段使用固定宽度类型，保证 32/64 位与不同架构
 * 上的布局一致；comm 保存内核截断后的进程名（最多 15 字符加结尾零）。
 */
struct bcc_event_header {
	__u32 pid;
	__u32 uid;
	__s64 ts_ns;
	char comm[16];
};

/*
 * 所有工具共用的事件载荷结构。公共头部之后提供四个通用 64 位字段和两段
 * 字符串缓冲，用来承载不同工具的参数、返回值、路径与进程名；用户态按
 * 工具自身语义解释这些字段。固定布局保证 BPF 侧与用户态侧结构一致。
 */
struct bcc_tool_event {
	struct bcc_event_header header;
	__u64 a;
	__u64 b;
	__u64 c;
	__u64 d;
	char s1[64];
	char s2[256];
};

/*
 * 取当前线程所属进程的 TGID。bpf_get_current_pid_tgid() 高 32 位是 TGID、
 * 低 32 位是 TID；工具按进程聚合时应使用 TGID，按线程区分时使用 TID。
 */
static __always_inline __u32 bcc_current_pid(void)
{
	return (__u32)(bpf_get_current_pid_tgid() >> 32);
}

/*
 * 取当前线程 TID，用于区分同一进程中并发的同名函数调用。
 */
static __always_inline __u32 bcc_current_tid(void)
{
	return (__u32)bpf_get_current_pid_tgid();
}

/*
 * 填充事件公共头部。调用方应保证 event 指向足够大的可写内存，且首成员
 * 是 struct bcc_event_header；时间戳来自单调时钟，避免系统时间调整造成
 * 事件顺序错乱。
 */
static __always_inline void bcc_fill_header(struct bcc_event_header *header,
					    __u32 filter_pid)
{
	__u64 pid_tgid = bpf_get_current_pid_tgid();

	header->pid = (__u32)(pid_tgid >> 32);
	header->uid = (__u32)bpf_get_current_uid_gid();
	header->ts_ns = (__s64)bpf_ktime_get_ns();
	(void)filter_pid;
	bpf_get_current_comm(header->comm, sizeof(header->comm));
}

/*
 * 按目标 PID 过滤事件。filter_pid 为 0 时表示不过滤；非零时只有匹配
 * 的进程才会产生事件。该检查应在更新任何 map 之前执行，避免脏数据。
 */
static __always_inline bool bcc_pid_allowed(__u32 filter_pid)
{
	__u32 pid = (__u32)(bpf_get_current_pid_tgid() >> 32);

	return filter_pid == 0 || pid == filter_pid;
}

/*
 * 读取用户态写入的 PID 过滤配置并判断当前进程是否允许采集。
 * cfg 是工具声明的单元素 ARRAY map，key 0 的值为 0 表示不过滤，
 * 非零表示只采集该 PID。map 指针使用 void * 以适配匿名结构定义。
 */
static __always_inline bool bcc_cfg_pid_allowed(void *cfg)
{
	__u32 key = 0;
	__u32 *filter = bpf_map_lookup_elem(cfg, &key);

	return !filter || *filter == 0 || *filter == bcc_current_pid();
}

/*
 * 把事件写入 perf event array。events 是工具自己声明的 BPF_MAP_TYPE_PERF_EVENT_ARRAY
 * map 指针；libbpf 的 BPF map 定义是匿名结构，因此参数使用 void * 以匹配
 * bpf_perf_event_output 的辅助函数签名。使用 BPF_F_CURRENT_CPU 把事件写入
 * 当前 CPU 的缓冲区，避免跨 CPU 竞争。data 是工具特定事件结构，size 必须
 * 小于等于该结构实际大小。返回 bpf_perf_event_output 的原始结果，0 表示成功。
 */
static __always_inline long bcc_emit(void *ctx, void *events,
				     void *data, __u32 size)
{
	return bpf_perf_event_output(ctx, events, BPF_F_CURRENT_CPU, data,
				     size);
}

#endif /* __BCC_TOOLS_COMMON_BPF_H__ */
