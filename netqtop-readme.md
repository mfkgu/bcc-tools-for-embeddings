# netqtop 使用说明

## 用途

按网卡队列统计收发包

本工具由 BCC 的同名工具移植而来，用户态实现位于 `netqtop.c`，BPF 程序位于
`netqtop.bpf.c`，构建方式与项目中的 `memleak` 完全一致。

## 构建

在 `src/` 目录下执行：

```
make clean && make ARCH=arm64
```

构建产物：

- `./netqtop`：aarch64 静态链接的可执行文件
- `.output/netqtop.bpf.o`：带 BTF 的 BPF 目标文件，随工具一起部署

构建机需要 aarch64 交叉工具链、clang（BPF target）、bpftool以及静态
`libbpf.a`/`libelf.a`/`libz.a`。

## 用法

```
./netqtop [选项]
```

### 通用选项

- `-p PID`, `--pid PID`：只观测指定 PID；`0` 或省略表示不过滤。
- `-i SEC`, `--interval SEC`：输出或快照间隔秒数，范围 1～3600。
- `-b PATH`, `--btf PATH`：目标内核缺少 BTF 时，指定随工具分发的 BPF 目标文件。
- `-h`, `--help`：打印帮助信息。

### 本工具的挂载点

- 挂载类型：内核函数入口探针（kprobe）
- 目标：netif_receive_skb
- tracepoint/USDT provider：无
- 说明：BPF 程序是 SEC("kprobe")，原先按 tracepoint 挂载会返回 -EINVAL；已改为 kprobe 并挂到设备上存在的 netif_receive_skb 符号。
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

以下内容摘自原 BCC 工具目录的 `netqtop_example.txt`，用于说明该工具解决的问题、
典型负载、演示命令、示例输出以及字段含义。完整原文位于：

```
D:\work\ebpf\bcc-master\tools\netqtop_example.txt
```

```text
Demonstrations of netqtop.


netqtop traces the kernel functions performing packet transmit (xmit_one) 
and packet receive (__netif_receive_skb_core) on data link layer. The tool 
not only traces every packet via a specified network interface, but also accounts 
the PPS, BPS and average size of packets as well as packet amounts (categorized by 
size range) on sending and receiving direction respectively. Results are printed 
as tables, which can be used to understand traffic load allocation on each queue 
of interested network interface to see if it is balanced. And the overall performance 
is provided in the buttom.

For example, suppose you want to know current traffic on lo, and print result 
every second:
# ./netqtop.py -n lo -i 1
Thu Sep 10 11:28:39 2020
TX
 QueueID    avg_size   [0, 64)   [64, 512)  [512, 2K)  [2K, 16K)  [16K, 64K)
    0          88          0          9          0          0          0
 Total         88          0          9          0          0          0

RX
 QueueID    avg_size   [0, 64)   [64, 512)  [512, 2K)  [2K, 16K)  [16K, 64K)
    0          74          4          5          0          0          0
 Total         74          4          5          0          0          0
----------------------------------------------------------------------------
Thu Sep 10 11:28:40 2020
TX
 QueueID    avg_size   [0, 64)   [64, 512)  [512, 2K)  [2K, 16K)  [16K, 64K)
    0         233          0          3          1          0          0
 Total        233          0          3          1          0          0

RX
 QueueID    avg_size   [0, 64)   [64, 512)  [512, 2K)  [2K, 16K)  [16K, 64K)
    0         219          2          1          1          0          0
 Total        219          2          1          1          0          0
----------------------------------------------------------------------------

or you can just use the default mode
# ./netqtop.py -n lo
Thu Sep 10 11:27:45 2020
TX
 QueueID    avg_size   [0, 64)   [64, 512)  [512, 2K)  [2K, 16K)  [16K, 64K)
    0          92          0          7          0          0          0
 Total         92          0          7          0          0          0

RX
 QueueID    avg_size   [0, 64)   [64, 512)  [512, 2K)  [2K, 16K)  [16K, 64K)
    0          78          3          4          0          0          0
 Total         78          3          4          0          0          0
----------------------------------------------------------------------------
Thu Sep 10 11:27:46 2020
TX
 QueueID    avg_size   [0, 64)   [64, 512)  [512, 2K)  [2K, 16K)  [16K, 64K)
    0         179          0          5          1          0          0
 Total        179          0          5          1          0          0

RX
 QueueID    avg_size   [0, 64)   [64, 512)  [512, 2K)  [2K, 16K)  [16K, 64K)
    0         165          3          2          1          0          0
 Total        165          3          2          1          0          0
----------------------------------------------------------------------------

This NIC only has 1 queue.
If you want the tool to print results after a longer interval, specify seconds with -i:
# ./netqtop.py -n lo -i 3
Thu Sep 10 11:31:26 2020
TX
 QueueID    avg_size   [0, 64)   [64, 512)  [512, 2K)  [2K, 16K)  [16K, 64K)
    0          85          0         11          0          0          0
 Total         85          0         11          0          0          0

RX
 QueueID    avg_size   [0, 64)   [64, 512)  [512, 2K)  [2K, 16K)  [16K, 64K)
    0          71          5          6          0          0          0
 Total         71          5          6          0          0          0
----------------------------------------------------------------------------
Thu Sep 10 11:31:29 2020
TX
 QueueID    avg_size   [0, 64)   [64, 512)  [512, 2K)  [2K, 16K)  [16K, 64K)
    0         153          0          7          1          0          0
 Total        153          0          7          1          0          0

RX
 QueueID    avg_size   [0, 64)   [64, 512)  [512, 2K)  [2K, 16K)  [16K, 64K)
    0         139          4          3          1          0          0
 Total        139          4          3          1          0          0
----------------------------------------------------------------------------

To see PPS and BPS of each queue, use -t:
# ./netqtop.py -n lo -i 1 -t
Thu Sep 10 11:37:02 2020
TX
 QueueID    avg_size   [0, 64)   [64, 512)  [512, 2K)  [2K, 16K)  [16K, 64K)    BPS        PPS    
    0         114          0         10          0          0          0      1.11K       10.0
 Total        114          0         10          0          0          0      1.11K       10.0

RX
 QueueID    avg_size   [0, 64)   [64, 512)  [512, 2K)  [2K, 16K)  [16K, 64K)    BPS        PPS    
    0         100          4          6          0          0          0     1000.0       10.0
 Total        100          4          6          0          0          0     1000.0       10.0
-----------------------------------------------------------------------------------------------
Thu Sep 10 11:37:03 2020
TX
 QueueID    avg_size   [0, 64)   [64, 512)  [512, 2K)  [2K, 16K)  [16K, 64K)    BPS        PPS    
    0         271          0          3          1          0          0      1.06K        4.0
 Total        271          0          3          1          0          0      1.06K        4.0

RX
 QueueID    avg_size   [0, 64)   [64, 512)  [512, 2K)  [2K, 16K)  [16K, 64K)    BPS        PPS    
    0         257          2          1          1          0          0       1.0K        4.0
 Total        257          2          1          1          0          0       1.0K        4.0
-----------------------------------------------------------------------------------------------

When filtering multi-queue NICs, you do not need to specify the number of queues, 
the tool calculates it for you:
# ./netqtop.py -n eth0 -t
Thu Sep 10 11:39:21 2020
TX
 QueueID    avg_size   [0, 64)   [64, 512)  [512, 2K)  [2K, 16K)  [16K, 64K)    BPS        PPS    
    0           0          0          0          0          0          0        0.0        0.0
    1           0          0          0          0          0          0        0.0        0.0
    2           0          0          0          0          0          0        0.0        0.0
    3           0          0          0          0          0          0        0.0        0.0
    4           0          0          0          0          0          0        0.0        0.0
    5           0          0          0          0          0          0        0.0        0.0
    6           0          0          0          0          0          0        0.0        0.0
    7           0          0          0          0          0          0        0.0        0.0
    8          54          2          0          0          0          0      108.0        2.0
    9         161          0          9          0          0          0      1.42K        9.0
   10           0          0          0          0          0          0        0.0        0.0
   11           0          0          0          0          0          0        0.0        0.0
   12           0          0          0          0          0          0        0.0        0.0
   13           0          0          0          0          0          0        0.0        0.0
   14           0          0          0          0          0          0        0.0        0.0
   15           0          0          0          0          0          0        0.0        0.0
   16           0          0          0          0          0          0        0.0        0.0
   17           0          0          0          0          0          0        0.0        0.0
   18           0          0          0          0          0          0        0.0        0.0
   19           0          0          0          0          0          0        0.0        0.0
   20           0          0          0          0          0          0        0.0        0.0
   21           0          0          0          0          0          0        0.0        0.0
   22           0          0          0          0          0          0        0.0        0.0
   23           0          0          0          0          0          0        0.0        0.0
   24           0          0          0          0          0          0        0.0        0.0
   25           0          0          0          0          0          0        0.0        0.0
   26           0          0          0          0          0          0        0.0        0.0
   27           0          0          0          0          0          0        0.0        0.0
   28           0          0          0          0          0          0        0.0        0.0
   29           0          0          0          0          0          0        0.0        0.0
[...] 原文更长，完整内容请查看上方路径
```

### 与原 BCC 版本的差异

- 原文档中的专用选项（例如 `-x`、`-T`、`-t`、`-n`、按正则过滤等）在当前移植版本中尚未全部实现；当前统一提供 `-p`、`-i`、`-b`、`-h` 四个通用选项。
- 原文档输出列与当前通用事件字段尚未一一对应；在 arm64 设备上验证时，需要按上述示例逐项核对并补齐字段含义。
- 原文档中的示例负载用于说明工具用途；当前实现只保证编译、加载和事件骨架可用，不保证示例输出逐行一致。

## 部署与权限

只需拷贝 `./netqtop` 与 `.output/netqtop.bpf.o` 两个文件到目标设备，二者同名配对，
不依赖 Python、BCC 或其他工具的 BPF 对象。内核缺少 BTF 时使用：

```
./netqtop --btf netqtop.bpf.o
```

加载 BPF 程序通常需要 root 权限或 `CAP_BPF`/`CAP_PERFMON` 等 capability。
等待事件使用阻塞式 `perf_buffer__poll` 或定时睡眠，空闲时不会占用处理器；
收到 `SIGINT`/`SIGTERM` 后会卸载探针并正常退出。
