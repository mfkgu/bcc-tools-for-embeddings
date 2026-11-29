/* SPDX-License-Identifier: (LGPL-2.1 OR BSD-2-Clause) */
#ifndef __MEMLEAK_H__
#define __MEMLEAK_H__

/* 分配函数类型，写入 allocs/pending 值中，便于后续扩展按函数分类统计。 */
enum memleak_alloc_kind {
	MEMLEAK_KIND_MALLOC = 0,
	MEMLEAK_KIND_CALLOC,
	MEMLEAK_KIND_REALLOC,
	MEMLEAK_KIND_POSIX_MEMALIGN,
	MEMLEAK_KIND_MEMALIGN,
	MEMLEAK_KIND_MAX,
};

#define MEMLEAK_COMM_LEN		16
#define MEMLEAK_PID_FILTER_ALL		0
#define MEMLEAK_PENDING_MAX		8192
#define MEMLEAK_STATS_MAX		4096
#define MEMLEAK_PIDS_MAX		4096
#define MEMLEAK_CLEANUP_BATCH		256
#define MEMLEAK_PENDING_TTL_NS		(10ULL * 1000ULL * 1000ULL * 1000ULL)
#define MEMLEAK_GROWTH_THRESHOLD	2
#define MEMLEAK_MAX_ALLOC_BYTES		(1ULL << 40)

/* allocs map 的键：进程 TGID + 用户态返回的分配指针，二者唯一确定一次存活分配。 */
struct memleak_alloc_key {
	unsigned int pid;
	unsigned long long ptr;
};

/* allocs map 的值：分配大小、记录时间与函数类型；free 时按大小扣减存活统计。 */
struct memleak_alloc_val {
	unsigned long long size;
	unsigned long long ts;
	unsigned int kind;
};

/* pending map 的键：pid + tid + callsite；目前 callsite 恒为 0，实际用前两项配对。 */
struct memleak_pending_key {
	unsigned int pid;
	unsigned int tid;
	unsigned long long callsite;
};

/*
 * pending map 的值：入口保存的分配参数。
 * old_ptr 用于 realloc 的旧指针；aux 在 posix_memalign 中保存输出参数地址；
 * ts 用于用户态清理超时的未配对项。
 */
struct memleak_pending_val {
	unsigned long long size;
	unsigned long long old_ptr;
	unsigned long long aux;
	unsigned long long ts;
	unsigned int kind;
};

/*
 * 单个进程的聚合统计，保存在 stats（PERCPU_HASH）的每个 CPU 副本中。
 * alloc/free 次数与字节数用于核对调用行为；live_* 是泄漏判断的主要依据；
 * unmatched_free 与 dropped 用于提示统计不完整的情况，避免误判。
 */
struct memleak_stat {
	char comm[MEMLEAK_COMM_LEN];
	unsigned long long alloc_calls;
	unsigned long long free_calls;
	unsigned long long alloc_ok;
	unsigned long long alloc_fail;
	unsigned long long alloc_bytes;
	unsigned long long free_bytes;
	unsigned long long live_bytes;
	unsigned long long live_allocs;
	unsigned long long unmatched_free;
	unsigned long long dropped;
	unsigned long long last_active;
};

/*
 * 预留的 PID 键值结构。当前 allowed_pids 直接使用 unsigned int 作为键/值，
 * 这里保留定义以便未来需要扩展 PID 属性时不改变 map 的 ABI。
 */
struct memleak_pid_key {
	unsigned int pid;
};

struct memleak_pid_val {
	unsigned int allow;
};

#endif /* __MEMLEAK_H__ */
