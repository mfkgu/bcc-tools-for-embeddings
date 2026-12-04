# dcstat 使用说明

## 用途

目录项缓存统计

本工具由 BCC 的同名工具移植而来，用户态实现位于 `dcstat.c`，BPF 程序位于
`dcstat.bpf.c`，构建方式与项目中的 `memleak` 完全一致。

## 构建

在 `src/` 目录下执行：

```
make clean && make ARCH=arm64
```

构建产物：

- `./dcstat`：aarch64 静态链接的可执行文件
- `.output/dcstat.bpf.o`：带 BTF 的 BPF 目标文件，随工具一起部署

构建机需要 aarch64 交叉工具链、clang（BPF target）、bpftool以及静态
`libbpf.a`/`libelf.a`/`libz.a`。

## 用法

```
./dcstat [选项]
```

### 通用选项

- `-p PID`, `--pid PID`：只观测指定 PID；`0` 或省略表示不过滤。
- `-i SEC`, `--interval SEC`：输出或快照间隔秒数，范围 1～3600。
- `-b PATH`, `--btf PATH`：目标内核缺少 BTF 时，指定随工具分发的 BPF 目标文件。
- `-h`, `--help`：打印帮助信息。

### 本工具的挂载点

- 挂载类型：内核函数入口探针（kprobe）
- 目标：d_lookup
- tracepoint/USDT provider：无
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

以下内容摘自原 BCC 工具目录的 `dcstat_example.txt`，用于说明该工具解决的问题、
典型负载、演示命令、示例输出以及字段含义。完整原文位于：

```
D:\work\ebpf\bcc-master\tools\dcstat_example.txt
```

```text
Demonstrations of dcstat, the Linux eBPF/bcc version.


dcstat shows directory entry cache (dcache) statistics. For example:

# ./dcstat 
TIME         REFS/s   SLOW/s   MISS/s     HIT%
08:11:47:      2059      141       97    95.29
08:11:48:     79974      151      106    99.87
08:11:49:    192874      146      102    99.95
08:11:50:      2051      144      100    95.12
08:11:51:     73373    17239    17194    76.57
08:11:52:     54685    25431    25387    53.58
08:11:53:     18127     8182     8137    55.12
08:11:54:     22517    10345    10301    54.25
08:11:55:      7524     2881     2836    62.31
08:11:56:      2067      141       97    95.31
08:11:57:      2115      145      101    95.22

The output shows the total references per second ("REFS/s"), the number that
took a slower code path to be processed ("SLOW/s"), the number of dcache misses
("MISS/s"), and the hit ratio as a percentage. By default, an interval of 1
second is used.

At 08:11:49, there were 192 thousand references, which almost entirely hit
from the dcache, with a hit ration of 99.95%. A little later, starting at
08:11:51, a workload began that walked many uncached files, reducing the hit
ratio to 53%, and more importantly, a miss rate of over 10 thousand per second.


Here's an interesting workload:

# ./dcstat 
TIME         REFS/s   SLOW/s   MISS/s     HIT%
08:15:53:    250683      141       97    99.96
08:15:54:    266115      145      101    99.96
08:15:55:    268428      141       97    99.96
08:15:56:    260389      143       99    99.96

It's a 99.96% hit ratio, and these are all negative hits: accessing a file that
does not exist. Here's the C program that generated the workload:

# cat -n badopen.c
     1	#include <sys/types.h>
     2	#include <sys/stat.h>
     3	#include <fcntl.h>
     4	
     5	int
     6	main(int argc, char *argv[])
     7	{
     8	    int fd;
     9	    while (1) {
    10	        fd = open("bad", O_RDONLY);
    11	    }
    12	    return 0;
    13	}

This is a simple workload generator than tries to open a missing file ("bad")
as quickly as possible.


Lets see what happens if the workload attempts to open a different filename
each time (which is also a missing file), using the following C code:

# cat -n badopen2.c
     1	#include <sys/types.h>
     2	#include <sys/stat.h>
     3	#include <fcntl.h>
     4	#include <stdio.h>
     5	
     6	int
     7	main(int argc, char *argv[])
     8	{
     9	    int fd, i = 0;
    10	    char buf[128] = {};
    11	
    12	    while (1) {
    13	        sprintf(buf, "bad%d", i++);
    14	        fd = open(buf, O_RDONLY);
    15	    }
    16	    return 0;
    17	}

Here's dcstat:

# ./dcstat 
TIME         REFS/s   SLOW/s   MISS/s     HIT%
08:18:52:    241131   237544   237505     1.51
08:18:53:    238210   236323   236278     0.82
08:18:54:    235259   233307   233261     0.85
08:18:55:    233144   231256   231214     0.83
08:18:56:    231981   230097   230053     0.83


dcstat also supports an optional interval and optional count. For example,
printing 5 second summaries 3 times:

# ./dcstat 5 3
TIME         REFS/s   SLOW/s   MISS/s     HIT%
08:20:03:      2085      143       99    95.23
08:20:08:      2077      143       98    95.24
08:20:14:      2071      144      100    95.15


USAGE message:

# ./dcstat -h
USAGE: ./dcstat [interval [count]]
```

### 与原 BCC 版本的差异

- 原文档中的专用选项（例如 `-x`、`-T`、`-t`、`-n`、按正则过滤等）在当前移植版本中尚未全部实现；当前统一提供 `-p`、`-i`、`-b`、`-h` 四个通用选项。
- 原文档输出列与当前通用事件字段尚未一一对应；在 arm64 设备上验证时，需要按上述示例逐项核对并补齐字段含义。
- 原文档中的示例负载用于说明工具用途；当前实现只保证编译、加载和事件骨架可用，不保证示例输出逐行一致。

## 部署与权限

只需拷贝 `./dcstat` 与 `.output/dcstat.bpf.o` 两个文件到目标设备，二者同名配对，
不依赖 Python、BCC 或其他工具的 BPF 对象。内核缺少 BTF 时使用：

```
./dcstat --btf dcstat.bpf.o
```

加载 BPF 程序通常需要 root 权限或 `CAP_BPF`/`CAP_PERFMON` 等 capability。
等待事件使用阻塞式 `perf_buffer__poll` 或定时睡眠，空闲时不会占用处理器；
收到 `SIGINT`/`SIGTERM` 后会卸载探针并正常退出。
