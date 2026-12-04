# BCC 工具移植清单

本文件记录 `port-bcc-tools-to-libbpf` 变更的移植范围与分组。每一行 `- 工具名` 对应原
`D:\work\ebpf\bcc-master\tools\<工具名>.py` 的一个可执行工具，移植后在 `src/` 下按
`memleak` 的格式生成两个独立源文件：`<工具名>.c`（用户态）与 `<工具名>.bpf.c`（BPF
程序），由 `src/Makefile` 的 `TOOLS` 列表统一构建并产出同名二进制与 BPF 对象。

范围说明：

- 原目录共有 102 个 `.py` 工具；`memleak.py` 已由项目现有 `memleak` 实现，明确排除，
  不在本清单中，也不在任何新增构建目标中。
- `deadlock.c` 与 `netqtop.c` 不是独立工具，而是 `deadlock.py` / `netqtop.py` 运行时读取的
  BCC BPF 源码片段；它们的能力分别并入下方 `deadlock` 与 `netqtop` 两个工具的 `.bpf.c`。
- 因此本清单共 101 个工具，分为六组，与 `tasks.md` 的 2.1～5.1 一一对应。
- 具体完成状态以 `openspec/changes/port-bcc-tools-to-libbpf/tasks.md` 的任务勾选为准，
  本清单只记录范围与机制分类，避免两处状态不一致。

## 2.1 进程与文件生命周期（13 个）

- execsnoop — kprobe，execve 族调用入口，输出 PID/PPID/comm/参数
- exitsnoop — tracepoint，进程退出事件，输出 PID/PPID/退出码/运行时长
- opensnoop — kprobe，open/openat 调用返回，输出 PID/comm/fd/路径/返回码
- statsnoop — kprobe，stat 族调用返回，输出 PID/comm/路径/返回码
- filegone — kprobe，文件删除与重命名相关调用
- filelife — kprobe，文件创建到删除的生命周期
- fileslower — kprobe，慢速文件读写，按延迟阈值过滤
- filetop — kprobe，按进程聚合文件读写次数与字节数
- readahead — kprobe，readahead 调用与命中情况
- ttysnoop — kprobe，tty 读写事件
- oomkill — kprobe，OOM killer 选中进程事件
- pidpersec — kprobe，每秒新建进程数统计
- drsnoop — kprobe/tracepoint，直接回收页事件

## 2.2 文件系统延迟与分布（11 个）

- btrfsdist — kprobe，btrfs 操作延迟直方图
- btrfsslower — kprobe，btrfs 慢操作
- ext4dist — kprobe，ext4 操作延迟直方图
- ext4slower — kprobe，ext4 慢操作
- f2fsslower — kprobe，f2fs 慢操作
- nfsdist — kprobe，NFS 操作延迟直方图
- nfsslower — kprobe，NFS 慢操作
- xfsdist — kprobe，XFS 操作延迟直方图
- xfsslower — kprobe，XFS 慢操作
- zfsdist — kprobe，ZFS 操作延迟直方图
- zfsslower — kprobe，ZFS 慢操作

## 2.3 VFS、缓存与内存（14 个）

- vfscount — kprobe，VFS 调用计数
- vfsstat — kprobe，VFS 调用每秒统计
- cachestat — kprobe，页缓存命中/缺失统计
- dcstat — kprobe，目录项缓存统计
- dcsnoop — kprobe，目录项缓存查找事件
- dirtop — kprobe，按进程统计脏页与写回
- mdflush — kprobe，MD 设备刷新事件
- mountsnoop — kprobe，挂载/卸载事件
- shmsnoop — kprobe，共享内存系统调用
- sofdsnoop — kprobe，socket 文件描述符事件
- solisten — kprobe，监听 socket 事件与队列溢出
- syncsnoop — kprobe，sync 族系统调用
- swapin — kprobe，换入页事件
- slabratetop — kprobe，slab 分配速率统计

## 2.4 信号、中断与杂项（13 个）

- bindsnoop — kprobe，bind 调用与地址族
- capable — kprobe，cap_capable 权限检查
- killsnoop — kprobe，kill 系统调用
- hardirqs — tracepoint，硬中断延迟统计
- softirqs — tracepoint，软中断延迟统计
- kvmexit — tracepoint，KVM vmexit 事件
- criticalstat — tracepoint/raw tracepoint，关键区延迟
- compactsnoop — kprobe/tracepoint，内存压缩事件
- inject — kprobe，按错误注入规则修改系统调用返回
- ppchcalls — kprobe/tracepoint，ppc 超调用统计
- virtiostat — tracepoint，virtio 设备 IO 统计
- cpudist — kprobe，进程在 CPU 上的运行时间分布
- syscount — tracepoint，系统调用计数

## 3.1 块设备与调度（9 个）

- biolatency — tracepoint，块设备 IO 延迟直方图
- biolatpcts — raw tracepoint，块 IO 延迟百分位
- biopattern — tracepoint，块 IO 随机/顺序模式
- biosnoop — tracepoint，块 IO 事件流
- biotop — tracepoint，按进程聚合块 IO
- bitesize — tracepoint，块 IO 大小分布
- runqlat — tracepoint，运行队列等待延迟
- runqlen — perf event，运行队列长度采样
- runqslower — tracepoint，运行队列等待超过阈值的事件

## 3.2 CPU、调用栈与 perf event（9 个）

- cpuunclaimed — perf event，未使用的 CPU 时间采样
- offcputime — kprobe/timer，进程脱离 CPU 的时间统计
- offwaketime — kprobe，唤醒延迟与 off-CPU 时间
- profile — perf event，按周期采样调用栈
- llcstat — perf event，末级缓存命中统计
- wakeuptime — tracepoint，唤醒延迟统计
- wqlat — tracepoint，等待队列延迟
- klockstat — kprobe，内核锁持有/等待时间
- cachetop — kprobe，按进程统计缓存命中率（文本表格替代 curses）

## 3.3 TCP 与网络流（14 个）

- tcpaccept — kprobe，accept 事件
- tcpcong — tracepoint，拥塞控制状态变化
- tcpconnect — kprobe，connect 事件
- tcpconnlat — kprobe，连接延迟
- tcpdrop — tracepoint，丢包事件
- tcplife — tracepoint，TCP 连接生命周期
- tcpretrans — tracepoint，重传事件
- tcprtt — kprobe/tracepoint，RTT 分布
- tcpstates — tracepoint，TCP 状态迁移
- tcpsubnet — tracepoint，按子网聚合流量
- tcpsynbl — tracepoint，SYN backlog 统计
- tcptop — tracepoint，按进程聚合 TCP 流量
- tcptracer — kprobe，TCP 连接建立/关闭事件
- rdmaucma — kprobe，RDMA CM 事件

## 4.1 用户态函数与动态符号（11 个）

- bashreadline — uprobe，bash readline 读取命令行
- gethostlatency — uprobe，DNS 解析延迟
- threadsnoop — uprobe，pthread_create 事件
- funclatency — kprobe/uprobe，函数延迟分布
- funcslower — kprobe/uprobe，慢函数调用
- funcinterval — kprobe/uprobe，函数调用间隔
- funccount — kprobe/uprobe，函数调用计数
- stackcount — kprobe/uprobe，按调用栈计数
- trace — kprobe/uprobe/tracepoint，通用事件打印
- argdist — kprobe/uprobe，按参数表达式聚合
- sslsniff — uprobe，SSL 读写明文

## 4.2 USDT（5 个）

- dbstat — USDT，数据库查询事件统计
- dbslower — USDT，慢数据库查询
- mysqld_qslower — USDT，慢 MySQL 查询
- bpflist — USDT，列出可挂载的 USDT 探针
- tplist — USDT，列出 tracepoint 与 USDT 探针

## 5.1 BPF 片段改写（2 个）

- deadlock — uprobe/kretprobe，互斥锁环检测；原 `deadlock.c` 为 BPF 源码片段
- netqtop — tracepoint，网卡队列收发统计；原 `netqtop.c` 为 BPF 源码片段
