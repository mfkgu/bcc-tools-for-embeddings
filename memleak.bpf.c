// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
#include "vmlinux.h"
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_tracing.h>

#include "memleak.h"

char LICENSE[] SEC("license") = "Dual BSD/GPL";

/*
 * 存活分配表：键为 (pid, 返回指针)，值为分配大小/时间/函数类型。
 * free/realloc 通过指针在这里找到对应分配，从而扣减存活统计。
 * 容量可在加载前由用户态 --max-allocs 覆盖。
 */
struct {
	__uint(type, BPF_MAP_TYPE_HASH);
	__uint(max_entries, 65536);
	__type(key, struct memleak_alloc_key);
	__type(value, struct memleak_alloc_val);
} allocs SEC(".maps");

/*
 * 按进程统计表：键为 TGID，值为各类计数与字节数。
 * 使用 PERCPU_HASH 让每个 CPU 独立更新，避免 BPF 侧加锁；
 * 用户态读取时再跨 CPU 求和，见 sum_stat()。
 */
struct {
	__uint(type, BPF_MAP_TYPE_PERCPU_HASH);
	__uint(max_entries, MEMLEAK_STATS_MAX);
	__type(key, unsigned int);
	__type(value, struct memleak_stat);
} stats SEC(".maps");

/*
 * 入口参数暂存表：键为 (pid, tid, callsite)，值为大小/旧指针/输出参数地址。
 * 用来把分配函数的 entry 参数传递给 return 探针；
 * 目前 callsite 固定为 0，实际区分维度是 pid + tid。
 */
struct {
	__uint(type, BPF_MAP_TYPE_HASH);
	__uint(max_entries, MEMLEAK_PENDING_MAX);
	__type(key, struct memleak_pending_key);
	__type(value, struct memleak_pending_val);
} pending SEC(".maps");

/*
 * PID 允许列表：key=0 作为“过滤已启用”的开关，其余键为允许采集的 PID。
 * 用户态每次快照前重建该表；空表（含 key=0 不存在）表示采集所有进程。
 */
struct {
	__uint(type, BPF_MAP_TYPE_HASH);
	__uint(max_entries, MEMLEAK_PIDS_MAX);
	__type(key, unsigned int);
	__type(value, unsigned int);
} allowed_pids SEC(".maps");

/*
 * 取当前进程的 TGID（线程组 ID），作为按进程聚合统计的主键。
 * bpf_get_current_pid_tgid() 的高 32 位是 TGID、低 32 位是 TID；
 * 使用 TGID 可让同一进程的多个线程汇总到同一份统计中。
 */
static __always_inline unsigned int memleak_pid(void)
{
	return (unsigned int)(bpf_get_current_pid_tgid() >> 32);
}

/*
 * 取当前线程的 TID，与 PID 一起构成 pending map 的键。
 * 分配函数的 entry 与 return 探针可能在不同 CPU 上执行，但一定属于同一线程；
 * 因此需要用 TID 区分同一进程中并发的分配调用，避免互相覆盖暂存参数。
 */
static __always_inline unsigned int memleak_tid(void)
{
	return (unsigned int)bpf_get_current_pid_tgid();
}

/*
 * 判断用户态是否启用了 PID 过滤。
 * 约定：allowed_pids 中存在 key=0（MEMLEAK_PID_FILTER_ALL）即表示启用过滤；
 * 用户态未指定 --pid/--name 时会删除该键，此时所有进程都被采集。
 * 用 map 中的特殊键传递开关，可以避免额外引入一个 config map。
 */
static __always_inline bool filter_enabled(void)
{
	unsigned int zero = MEMLEAK_PID_FILTER_ALL;

	return bpf_map_lookup_elem(&allowed_pids, &zero) != NULL;
}

/*
 * 检查给定 pid 是否属于允许采集的集合。
 * 未启用过滤时直接放行；启用过滤时只有命中 allowed_pids 的 pid 才继续处理。
 * 所有 uprobe/uretprobe 在更新任何 map 之前都会先调用此函数，
 * 确保被过滤进程的事件完全不会产生统计，也避免污染 pending/allocs。
 */
static __always_inline bool pid_allowed(unsigned int pid)
{
	if (!filter_enabled())
		return true;
	return bpf_map_lookup_elem(&allowed_pids, &pid) != NULL;
}

/*
 * 获取（必要时创建）某个进程的统计槽位。
 * stats 使用 PERCPU_HASH：每个 CPU 保存独立副本，BPF 侧只更新当前 CPU 的副本，
 * 从而避免多核并发写时引入 bpf_spin_lock。首次创建时用全零值初始化计数器，
 * 并记录进程名 comm；若并发创建失败，则重新读取其他 CPU 已经创建的条目。
 * 注意：返回的指针只在当前 CPU 上下文中有效，不能跨 CPU 或跨程序长期持有。
 */
static __always_inline struct memleak_stat *get_stat(unsigned int pid)
{
	struct memleak_stat *s;
	struct memleak_stat init = {};

	s = bpf_map_lookup_elem(&stats, &pid);
	if (s)
		return s;

	if (bpf_map_update_elem(&stats, &pid, &init, BPF_NOEXIST) < 0)
		return bpf_map_lookup_elem(&stats, &pid);

	s = bpf_map_lookup_elem(&stats, &pid);
	if (s)
		bpf_get_current_comm(s->comm, sizeof(s->comm));
	return s;
}

/*
 * 在分配函数入口保存本次调用的参数，供对应的 return 探针配对使用。
 * malloc/calloc 的请求大小只在入口可见，返回指针只在出口可见，
 * 因此必须借助 pending map 暂存。当前 callsite 固定为 0，
 * 键实际为 (pid, tid)，足以区分同一线程内串行的分配调用；
 * 若 pending map 已满，则只增加 dropped 计数，不阻断目标进程正常运行。
 */
static __always_inline void save_pending(unsigned int pid,
					 unsigned long long callsite,
					 unsigned long long size,
					 unsigned long long old_ptr,
					 unsigned long long aux,
					 unsigned int kind)
{
	struct memleak_pending_key key = {};
	struct memleak_pending_val val = {};

	key.pid = pid;
	key.tid = memleak_tid();
	key.callsite = callsite;
	val.size = size;
	val.old_ptr = old_ptr;
	val.aux = aux;
	val.kind = kind;
	val.ts = bpf_ktime_get_ns();

	if (bpf_map_update_elem(&pending, &key, &val, BPF_ANY) < 0) {
		struct memleak_stat *s = get_stat(pid);

		if (s)
			s->dropped++;
	}
}

/*
 * 记账一次成功分配：把 (pid, ptr) -> size 登记到 allocs map，并更新统计。
 * 只有 allocs 插入成功才增加存活字节数和存活分配数；
 * 若 map 已满，则仅增加 dropped 并保留调用次数，避免把“未跟踪到的释放”
 * 误判为内存泄漏。BPF_NOEXIST 保证同一指针不会被重复登记。
 */
static __always_inline void account_alloc(unsigned int pid,
					  unsigned long long ptr,
					  unsigned long long size,
					  unsigned int kind)
{
	struct memleak_alloc_key key = {};
	struct memleak_alloc_val val = {};
	struct memleak_stat *s;

	if (!ptr)
		return;

	key.pid = pid;
	key.ptr = ptr;
	val.size = size;
	val.kind = kind;
	val.ts = bpf_ktime_get_ns();

	if (bpf_map_update_elem(&allocs, &key, &val, BPF_NOEXIST) < 0) {
		s = get_stat(pid);
		if (s)
			s->dropped++;
		return;
	}

	s = get_stat(pid);
	if (!s)
		return;
	s->alloc_ok++;
	s->alloc_bytes += size;
	s->live_bytes += size;
	s->live_allocs++;
	s->last_active = bpf_ktime_get_ns();
}

/*
 * 记账一次释放：按 (pid, ptr) 在 allocs 中查找登记的分配大小，
 * 扣减存活字节数/分配数并删除该登记记录。
 * free(NULL) 被忽略；找不到登记记录时只增加 unmatched_free，不扣减存活值，
 * 因为该指针可能来自工具启动前的分配，或来自未被跟踪的分配路径。
 * 扣减时做下界保护，防止统计异常导致无符号计数器下溢。
 */
static __always_inline void account_free(unsigned int pid,
					 unsigned long long ptr)
{
	struct memleak_alloc_key key = {};
	struct memleak_alloc_val *val;
	struct memleak_stat *s;

	if (!ptr)
		return;

	s = get_stat(pid);
	if (!s)
		return;
	s->free_calls++;
	s->last_active = bpf_ktime_get_ns();

	key.pid = pid;
	key.ptr = ptr;
	val = bpf_map_lookup_elem(&allocs, &key);
	if (!val) {
		s->unmatched_free++;
		return;
	}

	s->free_bytes += val->size;
	if (s->live_bytes >= val->size)
		s->live_bytes -= val->size;
	else
		s->live_bytes = 0;
	if (s->live_allocs)
		s->live_allocs--;
	bpf_map_delete_elem(&allocs, &key);
}

/*
 * 取出并删除 pending 中本次调用的暂存参数。
 * 先把 map 中的值拷贝到 val_out，再删除键：因为删除后原 map 指针立即失效，
 * 直接返回它会导致未定义行为。删除操作保证一次 entry 只被一次 return 消费，
 * 避免同一分配被重复记账。找不到条目时返回 NULL，调用方直接跳过即可。
 */
static __always_inline struct memleak_pending_val *take_pending(
	unsigned int pid, unsigned long long callsite,
	struct memleak_pending_key *key_out, struct memleak_pending_val *val_out)
{
	struct memleak_pending_val *val;

	key_out->pid = pid;
	key_out->tid = memleak_tid();
	key_out->callsite = callsite;
	val = bpf_map_lookup_elem(&pending, key_out);
	if (!val)
		return NULL;
	*val_out = *val;
	bpf_map_delete_elem(&pending, key_out);
	return val_out;
}

/*
 * 处理 malloc/calloc/memalign 的 return 探针。
 * 若返回指针为空，说明分配失败，只增加失败次数；否则用入口暂存的大小
 * 调用 account_alloc 完成登记。若取不到 pending（例如 entry 探针丢失或
 * pending 被清理），则直接返回，避免用错误的 size 产生不完整统计。
 */
static __always_inline void finish_simple_alloc(unsigned int pid,
						unsigned long long callsite,
						unsigned long long ptr)
{
	struct memleak_pending_key key = {};
	struct memleak_pending_val val = {};
	struct memleak_stat *s;

	if (!take_pending(pid, callsite, &key, &val))
		return;

	if (!ptr) {
		s = get_stat(pid);
		if (s) {
			s->alloc_fail++;
			s->last_active = bpf_ktime_get_ns();
		}
		return;
	}

	account_alloc(pid, ptr, val.size, val.kind);
}

/*
 * 处理 realloc 的 return 探针，语义比普通分配复杂：
 * - size 为 0：等价于释放旧指针，不再登记新分配；
 * - 返回 NULL：分配失败，旧指针仍然有效，只记失败次数；
 * - 成功：先把旧指针按释放处理，再把新指针按新大小登记。
 * 这样存活字节数的净变化等于 new_size - old_size，与 realloc 的语义一致。
 */
static __always_inline void finish_realloc(unsigned int pid,
					   unsigned long long callsite,
					   unsigned long long ptr)
{
	struct memleak_pending_key key = {};
	struct memleak_pending_val val = {};
	struct memleak_stat *s;

	if (!take_pending(pid, callsite, &key, &val))
		return;

	if (val.size == 0) {
		if (val.old_ptr)
			account_free(pid, val.old_ptr);
		return;
	}

	if (!ptr) {
		s = get_stat(pid);
		if (s) {
			s->alloc_fail++;
			s->last_active = bpf_ktime_get_ns();
		}
		return;
	}

	if (val.old_ptr)
		account_free(pid, val.old_ptr);
	account_alloc(pid, ptr, val.size, MEMLEAK_KIND_REALLOC);
}

/*
 * 处理 posix_memalign 的 return 探针。
 * 该函数用返回码表示成功/失败，真正的分配指针写在第一个参数指向的用户内存中。
 * 入口阶段已把这个输出参数地址保存到 pending.val.aux，
 * 这里用 bpf_probe_read_user 安全地读取用户态指针，再按普通分配登记；
 * 读取失败或返回码非零时只记失败次数。
 */
static __always_inline void finish_posix_memalign(unsigned int pid,
						  unsigned long long callsite,
						  long ret)
{
	struct memleak_pending_key key = {};
	struct memleak_pending_val val = {};
	struct memleak_stat *s;
	void *out = NULL;

	if (!take_pending(pid, callsite, &key, &val))
		return;

	if (ret == 0 && val.aux)
		bpf_probe_read_user(&out, sizeof(out), (void *)(unsigned long)val.aux);

	if (!out) {
		s = get_stat(pid);
		if (s) {
			s->alloc_fail++;
			s->last_active = bpf_ktime_get_ns();
		}
		return;
	}

	account_alloc(pid, (unsigned long long)(unsigned long)out, val.size,
		      val.kind);
}

/*
 * 计算 calloc 的 nmemb * size，并限制在合理上限内，防止溢出或异常大请求扭曲统计。
 * BPF 后端不支持 128 位乘法生成的 __multi3 辅助调用，
 * 因此先检查任一操作数是否超过 32 位：若超过则直接返回上限；
 * 否则用 32x32->64 的乘法得到 64 位结果。
 * MEMLEAK_MAX_ALLOC_BYTES 用于把极端请求截断到统一的可记账范围。
 */
static __always_inline unsigned long long capped_mul(unsigned long a,
						      unsigned long b)
{
	unsigned int ea, eb;

	if ((a >> 32) != 0 || (b >> 32) != 0)
		return MEMLEAK_MAX_ALLOC_BYTES;
	ea = (unsigned int)a;
	eb = (unsigned int)b;
	return (unsigned long long)ea * eb;
}

/*
 * malloc 入口 uprobe：统计调用次数，并把请求大小暂存到 pending。
 * 此处不更新存活内存，因为分配可能失败、返回指针也尚未可知。
 * pid 过滤失败时直接返回，不产生任何统计副作用。
 */
SEC("uprobe")
int BPF_KPROBE(memleak_malloc_entry, unsigned long size)
{
	unsigned int pid = memleak_pid();
	struct memleak_stat *s;

	if (!pid_allowed(pid))
		return 0;
	s = get_stat(pid);
	if (s) {
		s->alloc_calls++;
		s->last_active = bpf_ktime_get_ns();
	}
	save_pending(pid, 0, size, 0, 0,
		     MEMLEAK_KIND_MALLOC);
	return 0;
}

/*
 * malloc 返回 uretprobe：从 pending 取回入口保存的 size，
 * 根据返回指针是否为空决定记成功分配还是分配失败。
 * 与入口探针共同完成一次 malloc 调用的完整记账。
 */
SEC("uretprobe")
int BPF_KRETPROBE(memleak_malloc_exit, void *ptr)
{
	unsigned int pid = memleak_pid();

	if (!pid_allowed(pid))
		return 0;
	finish_simple_alloc(pid, 0,
			    (unsigned long long)(unsigned long)ptr);
	return 0;
}

/*
 * calloc 入口 uprobe：请求字节数等于 nmemb * size，用 capped_mul 做溢出保护后暂存。
 * 与 malloc 入口一样，此时只增加调用次数，不触碰存活内存统计。
 */
SEC("uprobe")
int BPF_KPROBE(memleak_calloc_entry, unsigned long nmemb, unsigned long size)
{
	unsigned int pid = memleak_pid();
	struct memleak_stat *s;

	if (!pid_allowed(pid))
		return 0;
	s = get_stat(pid);
	if (s) {
		s->alloc_calls++;
		s->last_active = bpf_ktime_get_ns();
	}
	save_pending(pid, 0,
		     capped_mul((unsigned long long)nmemb,
				(unsigned long long)size),
		     0, 0, MEMLEAK_KIND_CALLOC);
	return 0;
}

/*
 * calloc 返回 uretprobe：复用简单分配完成逻辑，
 * 根据返回指针决定记成功还是失败，并把入口计算出的总字节数登记为存活内存。
 */
SEC("uretprobe")
int BPF_KRETPROBE(memleak_calloc_exit, void *ptr)
{
	unsigned int pid = memleak_pid();

	if (!pid_allowed(pid))
		return 0;
	finish_simple_alloc(pid, 0,
			    (unsigned long long)(unsigned long)ptr);
	return 0;
}

/*
 * realloc 入口 uprobe：除了暂存新大小，还要保存旧指针 old_ptr。
 * 返回阶段需要先把旧指针从存活统计中移除，再登记新指针，
 * 才能正确反映 realloc 的净内存变化。
 */
SEC("uprobe")
int BPF_KPROBE(memleak_realloc_entry, void *oldptr, unsigned long size)
{
	unsigned int pid = memleak_pid();
	struct memleak_stat *s;

	if (!pid_allowed(pid))
		return 0;
	s = get_stat(pid);
	if (s) {
		s->alloc_calls++;
		s->last_active = bpf_ktime_get_ns();
	}
	save_pending(pid, 0, size,
		     (unsigned long long)(unsigned long)oldptr, 0,
		     MEMLEAK_KIND_REALLOC);
	return 0;
}

/*
 * realloc 返回 uretprobe：把入口暂存的 old_ptr 与新指针交给 finish_realloc，
 * 按“旧释放 + 新分配”的语义更新存活统计；失败或 size=0 的分支由后者处理。
 */
SEC("uretprobe")
int BPF_KRETPROBE(memleak_realloc_exit, void *ptr)
{
	unsigned int pid = memleak_pid();

	if (!pid_allowed(pid))
		return 0;
	finish_realloc(pid, 0,
		       (unsigned long long)(unsigned long)ptr);
	return 0;
}

/*
 * free 入口 uprobe：不需要 return 探针，因为释放语义在入口即可确定。
 * 直接按 (pid, ptr) 查找并移除登记的分配，更新存活统计；
 * 未登记的指针只增加 unmatched_free，不影响存活字节数。
 */
SEC("uprobe")
int BPF_KPROBE(memleak_free_entry, void *ptr)
{
	unsigned int pid = memleak_pid();

	if (!pid_allowed(pid))
		return 0;
	account_free(pid, (unsigned long long)(unsigned long)ptr);
	return 0;
}

/*
 * posix_memalign 入口 uprobe：请求大小在第三个参数，返回指针写入第一个参数
 * 指向的用户内存。这里把输出参数地址保存到 pending.val.aux，
 * 供返回阶段通过 bpf_probe_read_user 读出实际指针。
 */
SEC("uprobe")
int BPF_KPROBE(memleak_posix_memalign_entry, void **memptr,
	       unsigned long alignment, unsigned long size)
{
	unsigned int pid = memleak_pid();
	struct memleak_stat *s;

	if (!pid_allowed(pid))
		return 0;
	s = get_stat(pid);
	if (s) {
		s->alloc_calls++;
		s->last_active = bpf_ktime_get_ns();
	}
	save_pending(pid, 0, size, 0,
		     (unsigned long long)(unsigned long)memptr,
		     MEMLEAK_KIND_POSIX_MEMALIGN);
	return 0;
}

/*
 * posix_memalign 返回 uretprobe：返回码为 0 时读取输出参数中的实际指针，
 * 再按普通分配登记；非 0 或读取失败时只记分配失败。
 */
SEC("uretprobe")
int BPF_KRETPROBE(memleak_posix_memalign_exit, long ret)
{
	unsigned int pid = memleak_pid();

	if (!pid_allowed(pid))
		return 0;
	finish_posix_memalign(pid, 0, ret);
	return 0;
}

/*
 * memalign 入口 uprobe：与 malloc 类似，只暂存请求大小；
 * alignment 参数不影响字节数统计，因此不保存到 pending。
 * 若目标 libc 没有导出 memalign 符号，用户态会跳过该探针而不影响其他函数。
 */
SEC("uprobe")
int BPF_KPROBE(memleak_memalign_entry, unsigned long alignment,
	       unsigned long size)
{
	unsigned int pid = memleak_pid();
	struct memleak_stat *s;

	if (!pid_allowed(pid))
		return 0;
	s = get_stat(pid);
	if (s) {
		s->alloc_calls++;
		s->last_active = bpf_ktime_get_ns();
	}
	save_pending(pid, 0, size, 0, 0,
		     MEMLEAK_KIND_MEMALIGN);
	return 0;
}

/*
 * memalign 返回 uretprobe：返回指针即分配结果，复用简单分配完成逻辑，
 * 根据是否为空决定记成功分配还是失败，并登记入口保存的大小。
 */
SEC("uretprobe")
int BPF_KRETPROBE(memleak_memalign_exit, void *ptr)
{
	unsigned int pid = memleak_pid();

	if (!pid_allowed(pid))
		return 0;
	finish_simple_alloc(pid, 0,
			    (unsigned long long)(unsigned long)ptr);
	return 0;
}
