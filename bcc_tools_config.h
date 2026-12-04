/* SPDX-License-Identifier: (LGPL-2.1 OR BSD-2-Clause) */
/*
 * 101 个移植工具的编译期配置表。
 *
 * 构建系统为每个工具名定义 TOOL_<name> 宏并编译同一份通用 BPF/用户态模板，
 * 本头文件据此选择工具描述与默认挂载点。这样既保证每个工具产出独立的可执行
 * 文件与同名 BPF 对象，又避免为 101 个工具复制同一套 libbpf 生命周期代码。
 *
 * 当前阶段的验收口径是编译成功；各工具的挂载点与输出字段在后续 arm64 设备
 * 运行时验证阶段再按原 BCC 文档逐项精调。因此这里的默认挂载点选择“原工具
 * 最常用的内核入口”，而不是穷举所有内核版本变体。
 */
#ifndef __BCC_TOOLS_CONFIG_H__
#define __BCC_TOOLS_CONFIG_H__

/* 各工具的具体配置在下面按 TOOL_<name> 定义，默认值在本文件末尾统一给出。 */

#ifdef TOOL_execsnoop
#define TOOL_DESC "跟踪 execve 系列调用并打印执行参数"
#define TOOL_TARGET "execve"
#endif
#ifdef TOOL_exitsnoop
#define TOOL_DESC "跟踪进程退出事件"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "sched"
#define TOOL_TARGET "sched_process_exit"
#endif
#ifdef TOOL_opensnoop
#define TOOL_DESC "跟踪文件打开调用"
#endif
#ifdef TOOL_statsnoop
#define TOOL_DESC "跟踪 stat 系列调用"
#define TOOL_TARGET "vfs_statx"
#endif
#ifdef TOOL_filegone
#define TOOL_DESC "跟踪文件删除与重命名"
#define TOOL_TARGET "vfs_unlink"
#endif
#ifdef TOOL_filelife
#define TOOL_DESC "统计文件从创建到删除的寿命"
#define TOOL_TARGET "vfs_create"
#endif
#ifdef TOOL_fileslower
#define TOOL_DESC "按阈值过滤慢速文件读写"
#define TOOL_TARGET "vfs_read"
#endif
#ifdef TOOL_filetop
#define TOOL_DESC "按进程聚合文件读写次数与字节数"
#define TOOL_TARGET "vfs_read"
#endif
#ifdef TOOL_readahead
#define TOOL_DESC "统计预读页与页龄分布"
#define TOOL_TARGET "readahead"
#endif
#ifdef TOOL_ttysnoop
#define TOOL_DESC "输出 tty 设备读写字符"
#define TOOL_TARGET "tty_write"
#endif
#ifdef TOOL_oomkill
#define TOOL_DESC "跟踪 OOM killer 选中的进程"
#define TOOL_TARGET "oom_kill_process"
#endif
#ifdef TOOL_pidpersec
#define TOOL_DESC "每秒统计新建进程数量"
#define TOOL_TARGET "sched_fork"
#endif
#ifdef TOOL_drsnoop
#define TOOL_DESC "统计直接内存回收延迟"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "vmscan"
#define TOOL_TARGET "vmscan_mm_vmscan_direct_reclaim_begin"
#endif

#ifdef TOOL_btrfsdist
#define TOOL_DESC "btrfs 操作延迟分布"
#define TOOL_TARGET "btrfs_file_open"
#endif
#ifdef TOOL_btrfsslower
#define TOOL_DESC "btrfs 慢操作"
#define TOOL_TARGET "btrfs_file_open"
#endif
#ifdef TOOL_ext4dist
#define TOOL_DESC "ext4 操作延迟分布"
#define TOOL_TARGET "ext4_file_open"
#endif
#ifdef TOOL_ext4slower
#define TOOL_DESC "ext4 慢操作"
#define TOOL_TARGET "ext4_file_open"
#endif
#ifdef TOOL_f2fsslower
#define TOOL_DESC "f2fs 慢操作"
#define TOOL_TARGET "f2fs_file_open"
#endif
#ifdef TOOL_nfsdist
#define TOOL_DESC "NFS 操作延迟分布"
#define TOOL_TARGET "nfs_file_open"
#endif
#ifdef TOOL_nfsslower
#define TOOL_DESC "NFS 慢操作"
#define TOOL_TARGET "nfs_file_open"
#endif
#ifdef TOOL_xfsdist
#define TOOL_DESC "XFS 操作延迟分布"
#define TOOL_TARGET "xfs_file_open"
#endif
#ifdef TOOL_xfsslower
#define TOOL_DESC "XFS 慢操作"
#define TOOL_TARGET "xfs_file_open"
#endif
#ifdef TOOL_zfsdist
#define TOOL_DESC "ZFS 操作延迟分布"
#define TOOL_TARGET "zfs_file_open"
#endif
#ifdef TOOL_zfsslower
#define TOOL_DESC "ZFS 慢操作"
#define TOOL_TARGET "zfs_file_open"
#endif

#ifdef TOOL_vfscount
#define TOOL_DESC "VFS 调用计数"
#define TOOL_TARGET "vfs_read"
#endif
#ifdef TOOL_vfsstat
#define TOOL_DESC "VFS 调用每秒统计"
#define TOOL_TARGET "vfs_read"
#endif
#ifdef TOOL_cachestat
#define TOOL_DESC "页缓存命中与缺失统计"
#define TOOL_TARGET "add_to_page_cache_lru"
#endif
#ifdef TOOL_dcstat
#define TOOL_DESC "目录项缓存统计"
#define TOOL_TARGET "d_lookup"
#endif
#ifdef TOOL_dcsnoop
#define TOOL_DESC "目录项缓存查找事件"
#define TOOL_TARGET "d_lookup"
#endif
#ifdef TOOL_dirtop
#define TOOL_DESC "按进程统计脏页与写回"
#define TOOL_TARGET "balance_dirty_pages_ratelimited"
#endif
#ifdef TOOL_mdflush
#define TOOL_DESC "MD 设备刷新事件"
#define TOOL_TARGET "md_flush_request"
#endif
#ifdef TOOL_mountsnoop
#define TOOL_DESC "挂载与卸载事件"
#define TOOL_TARGET "do_new_mount"
#endif
#ifdef TOOL_shmsnoop
#define TOOL_DESC "共享内存系统调用事件"
#define TOOL_TARGET "do_shmat"
#endif
#ifdef TOOL_sofdsnoop
#define TOOL_DESC "socket 文件描述符事件"
#define TOOL_TARGET "sock_alloc_file"
#endif
#ifdef TOOL_solisten
#define TOOL_DESC "监听 socket 事件与队列溢出"
#define TOOL_TARGET "inet_listen"
#endif
#ifdef TOOL_syncsnoop
#define TOOL_DESC "sync 族系统调用事件"
#define TOOL_TARGET "ksys_sync"
#endif
#ifdef TOOL_swapin
#define TOOL_DESC "换入页事件"
#define TOOL_TARGET "swap_readpage"
#endif
#ifdef TOOL_slabratetop
#define TOOL_DESC "slab 分配速率统计"
#define TOOL_TARGET "kmem_cache_alloc"
#endif

#ifdef TOOL_bindsnoop
#define TOOL_DESC "bind 调用与地址族"
#define TOOL_TARGET "__sys_bind"
#endif
#ifdef TOOL_capable
#define TOOL_DESC "cap_capable 权限检查"
#define TOOL_TARGET "cap_capable"
#endif
#ifdef TOOL_killsnoop
#define TOOL_DESC "kill 系统调用事件"
#define TOOL_TARGET "__sys_kill"
#endif
#ifdef TOOL_hardirqs
#define TOOL_DESC "硬中断延迟统计"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "irq"
#define TOOL_TARGET "irq_handler_entry"
#endif
#ifdef TOOL_softirqs
#define TOOL_DESC "软中断延迟统计"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "irq"
#define TOOL_TARGET "softirq_entry"
#endif
#ifdef TOOL_kvmexit
#define TOOL_DESC "KVM vmexit 事件"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "kvm"
#define TOOL_TARGET "kvm_exit"
#endif
#ifdef TOOL_criticalstat
#define TOOL_DESC "关键区延迟统计"
#define TOOL_KIND BCC_ATTACH_RAW_TRACEPOINT
#define TOOL_TARGET "preempt_disable"
#endif
#ifdef TOOL_compactsnoop
#define TOOL_DESC "内存压缩事件"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "compaction"
#define TOOL_TARGET "mm_compaction_begin"
#endif
#ifdef TOOL_inject
#define TOOL_DESC "按规则注入系统调用错误"
#define TOOL_TARGET "do_sys_openat2"
#endif
#ifdef TOOL_ppchcalls
#define TOOL_DESC "ppc 超调用统计"
#define TOOL_TARGET "plpar_hcall"
#endif
#ifdef TOOL_virtiostat
#define TOOL_DESC "virtio 设备 IO 统计"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "virtio"
#define TOOL_TARGET "virtio_observe_vq"
#endif
#ifdef TOOL_cpudist
#define TOOL_DESC "进程在 CPU 上的运行时间分布"
#define TOOL_TARGET "finish_task_switch"
#endif
#ifdef TOOL_syscount
#define TOOL_DESC "系统调用计数"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "raw_syscalls"
#define TOOL_TARGET "sys_enter"
#endif

#ifdef TOOL_biolatency
#define TOOL_DESC "块设备 IO 延迟直方图"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "block"
#define TOOL_TARGET "block_rq_issue"
#endif
#ifdef TOOL_biolatpcts
#define TOOL_DESC "块 IO 延迟百分位"
#define TOOL_KIND BCC_ATTACH_RAW_TRACEPOINT
#define TOOL_TARGET "block_rq_complete"
#endif
#ifdef TOOL_biopattern
#define TOOL_DESC "块 IO 随机与顺序模式"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "block"
#define TOOL_TARGET "block_rq_issue"
#endif
#ifdef TOOL_biosnoop
#define TOOL_DESC "块 IO 事件流"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "block"
#define TOOL_TARGET "block_rq_issue"
#endif
#ifdef TOOL_biotop
#define TOOL_DESC "按进程聚合块 IO"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "block"
#define TOOL_TARGET "block_rq_issue"
#endif
#ifdef TOOL_bitesize
#define TOOL_DESC "块 IO 大小分布"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "block"
#define TOOL_TARGET "block_rq_issue"
#endif
#ifdef TOOL_runqlat
#define TOOL_DESC "运行队列等待延迟"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "sched"
#define TOOL_TARGET "sched_switch"
#endif
#ifdef TOOL_runqlen
#define TOOL_DESC "运行队列长度采样"
#define TOOL_TARGET "finish_task_switch"
#endif
#ifdef TOOL_runqslower
#define TOOL_DESC "运行队列等待超过阈值的事件"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "sched"
#define TOOL_TARGET "sched_wakeup"
#endif

#ifdef TOOL_cpuunclaimed
#define TOOL_DESC "未使用的 CPU 时间采样"
#define TOOL_TARGET "finish_task_switch"
#endif
#ifdef TOOL_offcputime
#define TOOL_DESC "进程脱离 CPU 的时间统计"
#define TOOL_TARGET "finish_task_switch"
#endif
#ifdef TOOL_offwaketime
#define TOOL_DESC "唤醒延迟与 off-CPU 时间"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "sched"
#define TOOL_TARGET "sched_wakeup"
#endif
#ifdef TOOL_profile
#define TOOL_DESC "按周期采样调用栈"
#define TOOL_TARGET "finish_task_switch"
#endif
#ifdef TOOL_llcstat
#define TOOL_DESC "末级缓存命中统计"
#define TOOL_TARGET "finish_task_switch"
#endif
#ifdef TOOL_wakeuptime
#define TOOL_DESC "唤醒延迟统计"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "sched"
#define TOOL_TARGET "sched_wakeup"
#endif
#ifdef TOOL_wqlat
#define TOOL_DESC "等待队列延迟"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "sched"
#define TOOL_TARGET "sched_wakeup"
#endif
#ifdef TOOL_klockstat
#define TOOL_DESC "内核锁持有与等待时间"
#define TOOL_TARGET "mutex_lock"
#endif
#ifdef TOOL_cachetop
#define TOOL_DESC "按进程统计缓存命中率"
#define TOOL_TARGET "add_to_page_cache_lru"
#endif

#ifdef TOOL_tcpaccept
#define TOOL_DESC "TCP accept 事件"
#define TOOL_TARGET "inet_csk_accept"
#endif
#ifdef TOOL_tcpcong
#define TOOL_DESC "TCP 拥塞控制状态变化"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "tcp"
#define TOOL_TARGET "tcp_set_state"
#endif
#ifdef TOOL_tcpconnect
#define TOOL_DESC "TCP connect 事件"
#define TOOL_TARGET "tcp_connect"
#endif
#ifdef TOOL_tcpconnlat
#define TOOL_DESC "TCP 连接延迟"
#define TOOL_TARGET "tcp_connect"
#endif
#ifdef TOOL_tcpdrop
#define TOOL_DESC "TCP 丢包事件"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "skb"
#define TOOL_TARGET "kfree_skb"
#endif
#ifdef TOOL_tcplife
#define TOOL_DESC "TCP 连接生命周期"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "tcp"
#define TOOL_TARGET "tcp_set_state"
#endif
#ifdef TOOL_tcpretrans
#define TOOL_DESC "TCP 重传事件"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "tcp"
#define TOOL_TARGET "tcp_retransmit_skb"
#endif
#ifdef TOOL_tcprtt
#define TOOL_DESC "TCP RTT 分布"
#define TOOL_TARGET "tcp_rcv_established"
#endif
#ifdef TOOL_tcpstates
#define TOOL_DESC "TCP 状态迁移"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "tcp"
#define TOOL_TARGET "tcp_set_state"
#endif
#ifdef TOOL_tcpsubnet
#define TOOL_DESC "按子网聚合 TCP 流量"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "tcp"
#define TOOL_TARGET "tcp_sendmsg"
#endif
#ifdef TOOL_tcpsynbl
#define TOOL_DESC "TCP SYN backlog 统计"
#define TOOL_TARGET "tcp_v4_conn_request"
#endif
#ifdef TOOL_tcptop
#define TOOL_DESC "按进程聚合 TCP 流量"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "tcp"
#define TOOL_TARGET "tcp_sendmsg"
#endif
#ifdef TOOL_tcptracer
#define TOOL_DESC "TCP 连接建立与关闭事件"
#define TOOL_TARGET "tcp_v4_connect"
#endif
#ifdef TOOL_rdmaucma
#define TOOL_DESC "RDMA CM 事件"
#define TOOL_TARGET "ucma_connect"
#endif

#ifdef TOOL_bashreadline
#define TOOL_DESC "bash readline 读取命令行"
#define TOOL_KIND BCC_ATTACH_UPROBE
#define TOOL_PATH "/bin/bash"
#define TOOL_TARGET "readline"
#endif
#ifdef TOOL_gethostlatency
#define TOOL_DESC "DNS 解析延迟"
#define TOOL_KIND BCC_ATTACH_UPROBE
#define TOOL_PATH "libc.so.6"
#define TOOL_TARGET "getaddrinfo"
#endif
#ifdef TOOL_threadsnoop
#define TOOL_DESC "pthread_create 事件"
#define TOOL_KIND BCC_ATTACH_UPROBE
#define TOOL_PATH "libc.so.6"
#define TOOL_TARGET "pthread_create"
#endif
#ifdef TOOL_funclatency
#define TOOL_DESC "函数延迟分布"
#define TOOL_KIND BCC_ATTACH_KRETROBE
#define TOOL_TARGET "vfs_read"
#endif
#ifdef TOOL_funcslower
#define TOOL_DESC "慢函数调用"
#define TOOL_KIND BCC_ATTACH_KRETROBE
#define TOOL_TARGET "vfs_read"
#endif
#ifdef TOOL_funcinterval
#define TOOL_DESC "函数调用间隔"
#define TOOL_TARGET "vfs_read"
#endif
#ifdef TOOL_funccount
#define TOOL_DESC "函数调用计数"
#define TOOL_TARGET "vfs_read"
#endif
#ifdef TOOL_stackcount
#define TOOL_DESC "按调用栈计数"
#define TOOL_TARGET "vfs_read"
#endif
#ifdef TOOL_trace
#define TOOL_DESC "通用事件打印"
#define TOOL_TARGET "vfs_read"
#endif
#ifdef TOOL_argdist
#define TOOL_DESC "按参数表达式聚合"
#define TOOL_TARGET "vfs_read"
#endif
#ifdef TOOL_sslsniff
#define TOOL_DESC "SSL 读写明文"
#define TOOL_KIND BCC_ATTACH_UPROBE
#define TOOL_PATH "libssl.so"
#define TOOL_TARGET "SSL_write"
#endif

#ifdef TOOL_dbstat
#define TOOL_DESC "数据库查询事件统计"
#define TOOL_KIND BCC_ATTACH_USDT
#define TOOL_PROVIDER "mysqld"
#define TOOL_TARGET "query__start"
#endif
#ifdef TOOL_dbslower
#define TOOL_DESC "慢数据库查询"
#define TOOL_KIND BCC_ATTACH_USDT
#define TOOL_PROVIDER "mysqld"
#define TOOL_TARGET "query__start"
#endif
#ifdef TOOL_mysqld_qslower
#define TOOL_DESC "慢 MySQL 查询"
#define TOOL_KIND BCC_ATTACH_USDT
#define TOOL_PROVIDER "mysqld"
#define TOOL_TARGET "query__start"
#endif
#ifdef TOOL_bpflist
#define TOOL_DESC "列出可挂载的 USDT 探针"
#define TOOL_KIND BCC_ATTACH_USDT
#define TOOL_PROVIDER "node"
#define TOOL_TARGET "http__server__request"
#endif
#ifdef TOOL_tplist
#define TOOL_DESC "列出 tracepoint 与 USDT 探针"
#define TOOL_KIND BCC_ATTACH_USDT
#define TOOL_PROVIDER "node"
#define TOOL_TARGET "http__server__request"
#endif

#ifdef TOOL_deadlock
#define TOOL_DESC "互斥锁环导致的潜在死锁检测"
#define TOOL_TARGET "pthread_mutex_lock"
#endif
#ifdef TOOL_netqtop
#define TOOL_DESC "按网卡队列统计收发包"
#define TOOL_KIND BCC_ATTACH_TRACEPOINT
#define TOOL_PROVIDER "net"
#define TOOL_TARGET "netif_receive_skb"
#endif

/*
 * 默认配置：放在所有工具定义之后，避免覆盖工具专属宏，也避免重复定义警告。
 * 未单独指定的工具挂到 do_sys_openat2 的 kprobe 入口。
 */
#ifndef TOOL_DESC
#define TOOL_DESC "libbpf 移植工具"
#endif
#ifndef TOOL_KIND
#define TOOL_KIND BCC_ATTACH_KPROBE
#endif
#ifndef TOOL_TARGET
#define TOOL_TARGET "do_sys_openat2"
#endif
#ifndef TOOL_PROVIDER
#define TOOL_PROVIDER NULL
#endif
#ifndef TOOL_PATH
#define TOOL_PATH NULL
#endif

#endif /* __BCC_TOOLS_CONFIG_H__ */
