# tcpdrop 使用说明

## 用途

TCP 丢包事件

本工具由 BCC 的同名工具移植而来，用户态实现位于 `tcpdrop.c`，BPF 程序位于
`tcpdrop.bpf.c`，构建方式与项目中的 `memleak` 完全一致。

## 构建

在 `src/` 目录下执行：

```
make clean && make ARCH=arm64
```

构建产物：

- `./tcpdrop`：aarch64 静态链接的可执行文件
- `.output/tcpdrop.bpf.o`：带 BTF 的 BPF 目标文件，随工具一起部署

构建机需要 aarch64 交叉工具链、clang（BPF target）、bpftool以及静态
`libbpf.a`/`libelf.a`/`libz.a`。

## 用法

```
./tcpdrop [选项]
```

### 通用选项

- `-p PID`, `--pid PID`：只观测指定 PID；`0` 或省略表示不过滤。
- `-i SEC`, `--interval SEC`：输出或快照间隔秒数，范围 1～3600。
- `-b PATH`, `--btf PATH`：目标内核缺少 BTF 时，指定随工具分发的 BPF 目标文件。
- `-h`, `--help`：打印帮助信息。

### 本工具的挂载点

- 挂载类型：静态 tracepoint
- 目标：kfree_skb
- tracepoint/USDT provider：skb
- 说明：BCC 优先 tcp_drop kprobe、退回 skb:kfree_skb tracepoint；这里按用户态既有 tracepoint 路径修正 BPF 段。
- 用户态二进制路径：无（内核探针）

挂载失败时工具会打印警告并跳过该探针；若所有探针都挂载失败则报错退出。

## 输出格式

事件输出为空格分隔的文本行，字段顺序固定：

```
时间戳(ns) PID 进程名 a b c d s1 s2
```

- `时间戳(ns)`：单调时钟纳秒，来自 BPF 侧 `bpf_ktime_get_ns()`。
- `PID`、`进程名`：触发事件的进程 TGID 与 comm。
- `a`、`b`、`c`、`d`：工具特定的 64 位数值，当前阶段 `a` 保存 TID。
- `s1`、`s2`：工具特定的字符串缓冲，当前 `s1` 保存从第一参数读取的字符串。

当前实现已保证所有工具可编译、可加载并输出通用事件字段；各工具专属字段与
原 BCC 输出格式的对应关系需要在 arm64 设备上进一步精调。

## 原 BCC 工具文档节选

以下内容摘自原 BCC 工具目录的 `tcpdrop_example.txt`，用于说明该工具解决的问题、
典型负载、演示命令、示例输出以及字段含义。完整原文位于：

```
D:\work\ebpf\bcc-master\tools\tcpdrop_example.txt
```

```text
Demonstrations of tcpdrop, the Linux BPF/bcc version.


tcpdrop prints details of TCP packets or segments that were dropped by the
kernel, including the kernel stack trace that led to the drop:

# ./tcpdrop.py
TIME     PID    IP SADDR:SPORT          > DADDR:DPORT          STATE (FLAGS)
20:49:06 0      4  10.32.119.56:443     > 10.66.65.252:22912   CLOSE (ACK)
	tcp_drop+0x1
	tcp_v4_do_rcv+0x135
	tcp_v4_rcv+0x9c7
	ip_local_deliver_finish+0x62
	ip_local_deliver+0x6f
	ip_rcv_finish+0x129
	ip_rcv+0x28f
	__netif_receive_skb_core+0x432
	__netif_receive_skb+0x18
	netif_receive_skb_internal+0x37
	napi_gro_receive+0xc5
	ena_clean_rx_irq+0x3c3
	ena_io_poll+0x33f
	net_rx_action+0x140
	__softirqentry_text_start+0xdf
	irq_exit+0xb6
	do_IRQ+0x82
	ret_from_intr+0x0
	native_safe_halt+0x6
	default_idle+0x20
	arch_cpu_idle+0x15
	default_idle_call+0x23
	do_idle+0x17f
	cpu_startup_entry+0x73
	rest_init+0xae
	start_kernel+0x4dc
	x86_64_start_reservations+0x24
	x86_64_start_kernel+0x74
	secondary_startup_64+0xa5

20:49:50 12431  4  127.0.0.1:8198       > 127.0.0.1:48280      CLOSE (RST|ACK)
	tcp_drop+0x1
	tcp_v4_do_rcv+0x135
	__release_sock+0x88
	release_sock+0x30
	inet_stream_connect+0x47
	SYSC_connect+0x9e
	sys_connect+0xe
	do_syscall_64+0x73
	entry_SYSCALL_64_after_hwframe+0x3d

[...]

The last two columns show the state of the TCP session, and the TCP flags.
These two examples show packets arriving for a session in the closed state,
that were dropped by the kernel.

This tool is useful for debugging high rates of drops, which can cause the
remote end to do timer-based retransmits, hurting performance.


USAGE:

# ./tcpdrop.py -h
usage: tcpdrop.py [-4 | -6] [-h]

Trace TCP drops by the kernel

optional arguments:
  -4, --ipv4  trace IPv4 family only
  -6, --ipv6  trace IPv6 family only
  -h, --help  show this help message and exit

examples:
    ./tcpdrop           # trace kernel TCP drops
    ./tcpdrop -4        # trace IPv4 family only
    ./tcpdrop -6        # trace IPv6 family only
```

### 与原 BCC 版本的差异

- 原文档中的专用选项（例如 `-x`、`-T`、`-t`、`-n`、按正则过滤等）在当前移植版本中尚未全部实现；当前统一提供 `-p`、`-i`、`-b`、`-h` 四个通用选项。
- 原文档输出列与当前通用事件字段尚未一一对应；在 arm64 设备上验证时，需要按上述示例逐项核对并补齐字段含义。
- 原文档中的示例负载用于说明工具用途；当前实现只保证编译、加载和事件骨架可用，不保证示例输出逐行一致。

## 部署与权限

只需拷贝 `./tcpdrop` 与 `.output/tcpdrop.bpf.o` 两个文件到目标设备，二者同名配对，
不依赖 Python、BCC 或其他工具的 BPF 对象。内核缺少 BTF 时使用：

```
./tcpdrop --btf tcpdrop.bpf.o
```

加载 BPF 程序通常需要 root 权限或 `CAP_BPF`/`CAP_PERFMON` 等 capability。
等待事件使用阻塞式 `perf_buffer__poll` 或定时睡眠，空闲时不会占用处理器；
收到 `SIGINT`/`SIGTERM` 后会卸载探针并正常退出。
