# fileslower 使用说明

## 用途

按阈值过滤慢速文件读写

本工具由 BCC 的同名工具移植而来，用户态实现位于 `fileslower.c`，BPF 程序位于
`fileslower.bpf.c`，构建方式与项目中的 `memleak` 完全一致。

## 构建

在 `src/` 目录下执行：

```
make clean && make ARCH=arm64
```

构建产物：

- `./fileslower`：aarch64 静态链接的可执行文件
- `.output/fileslower.bpf.o`：带 BTF 的 BPF 目标文件，随工具一起部署

构建机需要 aarch64 交叉工具链、clang（BPF target）、bpftool以及静态
`libbpf.a`/`libelf.a`/`libz.a`。

## 用法

```
./fileslower [选项]
```

### 通用选项

- `-p PID`, `--pid PID`：只观测指定 PID；`0` 或省略表示不过滤。
- `-i SEC`, `--interval SEC`：输出或快照间隔秒数，范围 1～3600。
- `-b PATH`, `--btf PATH`：目标内核缺少 BTF 时，指定随工具分发的 BPF 目标文件。
- `-h`, `--help`：打印帮助信息。

### 本工具的挂载点

- 挂载类型：内核函数入口探针（kprobe）
- 目标：vfs_read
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

以下内容摘自原 BCC 工具目录的 `fileslower_example.txt`，用于说明该工具解决的问题、
典型负载、演示命令、示例输出以及字段含义。完整原文位于：

```
D:\work\ebpf\bcc-master\tools\fileslower_example.txt
```

```text
Demonstrations of fileslower, the Linux eBPF/bcc version.


fileslower shows file-based synchronous reads and writes slower than a
threshold. For example:

# ./fileslower 
Tracing sync read/writes slower than 10 ms
TIME(s)  COMM           PID    D BYTES   LAT(ms) FILENAME
0.000    randread.pl    4762   R 8192      12.70 data1
8.850    randread.pl    4762   R 8192      11.26 data1
12.852   randread.pl    4762   R 8192      10.43 data1

This showed a few reads from a "randread.pl" program, each 8 Kbytes in size,
and from a "data1" file. These all had over 10 ms latency.

This "latency" is measured from when the read or write was issued at the VFS
interface, to when it completed. This spans everything: block device I/O (disk
I/O), file system CPU cycles, file system locks, run queue latency, etc. This
is a better measure of the latency suffered by applications reading from the
file system than measuring this down at the block device interface.

Note that this only traces file reads and writes: other file system operations
(eg, directory operations, open(), fflush()) are not traced.


The threshold can be provided as an argument. Eg, I/O slower than 1 ms:

# ./fileslower 1
Tracing sync read/writes slower than 1 ms
TIME(s)  COMM           PID    D BYTES   LAT(ms) FILENAME
0.000    randread.pl    6925   R 8192       1.06 data1
0.082    randread.pl    6925   R 8192       2.42 data1
0.116    randread.pl    6925   R 8192       1.78 data1
0.153    randread.pl    6925   R 8192       2.31 data1
0.330    randread.pl    6925   R 8192       1.14 data1
0.345    randread.pl    6925   R 8192       1.52 data1
0.359    randread.pl    6925   R 8192       1.04 data1
0.532    randread.pl    6925   R 8192       2.56 data1
0.609    supervise      1892   W 18         3.65 status.new
0.610    randread.pl    6925   R 8192       1.37 data1
0.614    randread.pl    6925   R 8192       3.04 data1
0.729    randread.pl    6925   R 8192       2.90 data1
0.755    randread.pl    6925   R 8192       1.12 data1
0.762    randread.pl    6925   R 8192       2.62 data1
0.771    randread.pl    6925   R 8192       1.07 data1
0.816    randread.pl    6925   R 8192      10.50 data1
0.983    randread.pl    6925   R 8192       1.73 data1
0.989    randread.pl    6925   R 8192       2.12 data1
0.992    randread.pl    6925   R 8192       2.17 data1
1.001    randread.pl    6925   R 8192       1.93 data1
1.007    randread.pl    6925   R 8192       2.03 data1
1.210    randread.pl    6925   R 8192       1.82 data1
1.213    randread.pl    6925   R 8192       2.58 data1
1.219    randread.pl    6925   R 8192       2.20 data1
1.430    randread.pl    6925   R 8192       1.01 data1
1.448    randread.pl    6925   R 8192       2.22 data1
[...]

There's now much more output (this spans only 1.4 seconds, the previous output
spanned 12 seconds), and the lower threshold is catching more I/O.


In the following example, the file system caches were dropped before running
fileslower, and then in another session a "man ls" was executed. The command
and files read from disk can be seen:

# echo 3 > /proc/sys/vm/drop_caches; ./fileslower 1
Tracing sync read/writes slower than 1 ms
TIME(s)  COMM           PID    D BYTES   LAT(ms) FILENAME
0.000    bash           9647   R 128        5.83 man
0.050    man            9647   R 832       19.52 libmandb-2.6.7.1.so
0.066    man            9647   R 832       15.79 libman-2.6.7.1.so
0.123    man            9647   R 832       56.36 libpipeline.so.1.3.0
0.135    man            9647   R 832        9.79 libgdbm.so.3.0.0
0.323    man            9647   R 4096      59.52 locale.alias
0.540    man            9648   R 8192      11.11 ls.1.gz
0.558    man            9647   R 72         6.97 index.db
0.563    man            9647   R 4096       5.12 index.db
0.723    man            9658   R 128       12.06 less
0.725    man            9656   R 128       14.52 nroff
0.779    man            9655   R 128       68.86 tbl
0.814    nroff          9660   R 128       14.55 locale
0.830    pager          9658   R 4096      28.27 .lesshst
0.866    man            9654   R 128      163.12 preconv
0.980    nroff          9684   R 128       13.80 groff
0.999    groff          9684   R 4096      14.29 DESC
1.036    groff          9685   R 128        5.94 troff
1.038    groff          9686   R 128        7.76 grotty
1.065    troff          9685   R 4096       6.33 R
1.082    troff          9685   R 4096      10.52 BI
1.096    troff          9685   R 4096       8.70 troffrc
1.176    troff          9685   R 4096      80.12 composite.tmac
1.195    troff          9685   R 4096      19.20 fallbacks.tmac
1.202    troff          9685   R 4096       6.79 tty.tmac
1.221    troff          9685   R 4096       7.87 man.local
2.977    supervise      1876   W 18         4.23 status.new

This caught an individual I/O reaching 163.12 ms, for the "preconv" file. While
the file system cache was flushed, causing these to need to be read from disk,
the duration here may not be entirely disk I/O: it can include file system
locks, run queue latency, etc. These can be explored using other commands.


USAGE message:

# ./fileslower -h
usage: fileslower.py [-h] [-p PID] [-a] [min_ms]

Trace slow synchronous file reads and writes

positional arguments:
  min_ms             minimum I/O duration to trace, in ms (default 10)

optional arguments:
  -h, --help         show this help message and exit
  -p PID, --pid PID  trace this PID only
  -a, --all-files    include non-regular file types

examples:
    ./fileslower             # trace sync file I/O slower than 10 ms (default)
    ./fileslower 1           # trace sync file I/O slower than 1 ms
    ./fileslower -p 185      # trace PID 185 only
```

### 与原 BCC 版本的差异

- 原文档中的专用选项（例如 `-x`、`-T`、`-t`、`-n`、按正则过滤等）在当前移植版本中尚未全部实现；当前统一提供 `-p`、`-i`、`-b`、`-h` 四个通用选项。
- 原文档输出列与当前通用事件字段尚未一一对应；在 arm64 设备上验证时，需要按上述示例逐项核对并补齐字段含义。
- 原文档中的示例负载用于说明工具用途；当前实现只保证编译、加载和事件骨架可用，不保证示例输出逐行一致。

## 部署与权限

只需拷贝 `./fileslower` 与 `.output/fileslower.bpf.o` 两个文件到目标设备，二者同名配对，
不依赖 Python、BCC 或其他工具的 BPF 对象。内核缺少 BTF 时使用：

```
./fileslower --btf fileslower.bpf.o
```

加载 BPF 程序通常需要 root 权限或 `CAP_BPF`/`CAP_PERFMON` 等 capability。
等待事件使用阻塞式 `perf_buffer__poll` 或定时睡眠，空闲时不会占用处理器；
收到 `SIGINT`/`SIGTERM` 后会卸载探针并正常退出。
