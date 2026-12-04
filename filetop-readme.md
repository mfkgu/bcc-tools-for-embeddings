# filetop 使用说明

## 用途

按进程聚合文件读写次数与字节数

本工具由 BCC 的同名工具移植而来，用户态实现位于 `filetop.c`，BPF 程序位于
`filetop.bpf.c`，构建方式与项目中的 `memleak` 完全一致。

## 构建

在 `src/` 目录下执行：

```
make clean && make ARCH=arm64
```

构建产物：

- `./filetop`：aarch64 静态链接的可执行文件
- `.output/filetop.bpf.o`：带 BTF 的 BPF 目标文件，随工具一起部署

构建机需要 aarch64 交叉工具链、clang（BPF target）、bpftool以及静态
`libbpf.a`/`libelf.a`/`libz.a`。

## 用法

```
./filetop [选项]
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

以下内容摘自原 BCC 工具目录的 `filetop_example.txt`，用于说明该工具解决的问题、
典型负载、演示命令、示例输出以及字段含义。完整原文位于：

```
D:\work\ebpf\bcc-master\tools\filetop_example.txt
```

```text
Demonstrations of filetop, the Linux eBPF/bcc version.


filetop shows reads and writes by file, with process details. For example:

# ./filetop -C
Tracing... Output every 1 secs. Hit Ctrl-C to end

08:00:23 loadavg: 0.91 0.33 0.23 3/286 26635

PID    COMM             READS  WRITES R_Kb    W_Kb    T FILE
26628  ld               161    186    643     152     R built-in.o
26634  cc1              1      0      200     0       R autoconf.h
26618  cc1              1      0      200     0       R autoconf.h
26634  cc1              12     0      192     0       R tracepoint.h
26584  cc1              2      0      143     0       R mm.h
26634  cc1              2      0      143     0       R mm.h
26631  make             34     0      136     0       R auto.conf
26634  cc1              1      0      98      0       R fs.h
26584  cc1              1      0      98      0       R fs.h
26634  cc1              1      0      91      0       R sched.h
26634  cc1              1      0      78      0       R printk.c
26634  cc1              3      0      73      0       R mmzone.h
26628  ld               18     0      72      0       R hibernate.o
26628  ld               16     0      64      0       R suspend.o
26628  ld               16     0      64      0       R snapshot.o
26628  ld               16     0      64      0       R qos.o
26628  ld               13     0      52      0       R main.o
26628  ld               12     0      52      0       R swap.o
[...]

This shows various files read and written during a Linux kernel build. By
default the output is sorted by the total read size in Kbytes (R_Kb). Sorting
order can be changed via -s option. This is instrumenting at the VFS interface,
so this is reads and writes that may return entirely from the file system cache
(page cache).

While not printed, the average read and write size can be calculated by
dividing R_Kb by READS, and the same for writes.

The "T" column indicates the type of the file: "R" for regular files, "S" for
sockets, and "O" for other (including pipes). By default only regular files are
shown; use the -a option to show all file types.

This script works by tracing the vfs_read() and vfs_write() functions using
kernel dynamic tracing, which instruments explicit read and write calls. If
files are read or written using another means (eg, via mmap()), then they
will not be visible using this tool.

This should be useful for file system workload characterization when analyzing
the performance of applications.

Note that tracing VFS level reads and writes can be a frequent activity, and
this tool can begin to cost measurable overhead at high I/O rates.


A -C option will stop clearing the screen, and -r with a number will restrict
the output to that many rows (20 by default). For example, not clearing
the screen and showing the top 5 only:

# ./filetop -Cr 5
Tracing... Output every 1 secs. Hit Ctrl-C to end

08:05:11 loadavg: 0.75 0.35 0.25 3/285 822

PID    COMM             READS  WRITES R_Kb    W_Kb    T FILE
32672  cksum            5006   0      320384  0       R data1
809    run              2      0      8       0       R nsswitch.conf
811    run              2      0      8       0       R nsswitch.conf
804    chown            2      0      8       0       R nsswitch.conf

08:05:12 loadavg: 0.75 0.35 0.25 3/285 845

PID    COMM             READS  WRITES R_Kb    W_Kb    T FILE
32672  cksum            4986   0      319104  0       R data1
845    chown            2      0      8       0       R nsswitch.conf
828    run              2      0      8       0       R nsswitch.conf
835    run              2      0      8       0       R nsswitch.conf
830    run              2      0      8       0       R nsswitch.conf

08:05:13 loadavg: 0.75 0.35 0.25 3/285 868

PID    COMM             READS  WRITES R_Kb    W_Kb    T FILE
32672  cksum            4985   0      319040  0       R data1
857    run              2      0      8       0       R nsswitch.conf
858    run              2      0      8       0       R nsswitch.conf
859    run              2      0      8       0       R nsswitch.conf
848    run              2      0      8       0       R nsswitch.conf
[...]

This output shows a cksum command reading data1.


An optional interval and optional count can also be added to the end of the
command line. For example, for 1 second interval, and 3 summaries in total:

# ./filetop -Cr 5 -a 1 3
Tracing... Output every 1 secs. Hit Ctrl-C to end

08:08:20 loadavg: 0.30 0.42 0.31 3/282 5187

PID    COMM             READS  WRITES R_Kb    W_Kb    T FILE
12421  sshd             14101  0      225616  0       O ptmx
12296  sshd             4      0      64      0       O ptmx
12421  sshd             3      14104  48      778     S TCP
5178   run              2      0      8       0       R nsswitch.conf
5165   run              2      0      8       0       R nsswitch.conf

08:08:21 loadavg: 0.30 0.42 0.31 5/282 5210

PID    COMM             READS  WRITES R_Kb    W_Kb    T FILE
12421  sshd             9159   0      146544  0       O ptmx
12421  sshd             3      9161   48      534     S TCP
12296  sshd             1      0      16      0       S TCP
5188   run              2      0      8       0       R nsswitch.conf
5203   run              2      0      8       0       R nsswitch.conf

08:08:22 loadavg: 0.30 0.42 0.31 2/282 5233

PID    COMM             READS  WRITES R_Kb    W_Kb    T FILE
12421  sshd             26166  0      418656  0       O ptmx
12421  sshd             4      26171  64      1385    S TCP
12296  sshd             1      0      16      0       O ptmx
5214   run              2      0      8       0       R nsswitch.conf
5227   run              2      0      8       0       R nsswitch.conf
Detaching...

This example shows the -a option to include all file types. It caught heavy
socket I/O from an sshd process, showing up as non-regular file types (the "O"
for other, and "S" for socket, in the type column: "T").


USAGE message:

# ./filetop -h
usage: filetop.py [-h] [-a] [-C] [-r MAXROWS] [-p PID] [interval] [count]

File reads and writes by process

positional arguments:
  interval              output interval, in seconds
  count                 number of outputs

optional arguments:
  -h, --help            show this help message and exit
  -a, --all-files       include non-regular file types (sockets, FIFOs, etc)
  -C, --noclear         don't clear the screen
  -r MAXROWS, --maxrows MAXROWS
                        maximum rows to print, default 20
  -s {reads,writes,rbytes,wbytes}, --sort {reads,writes,rbytes,wbytes}
[...] 原文更长，完整内容请查看上方路径
```

### 与原 BCC 版本的差异

- 原文档中的专用选项（例如 `-x`、`-T`、`-t`、`-n`、按正则过滤等）在当前移植版本中尚未全部实现；当前统一提供 `-p`、`-i`、`-b`、`-h` 四个通用选项。
- 原文档输出列与当前通用事件字段尚未一一对应；在 arm64 设备上验证时，需要按上述示例逐项核对并补齐字段含义。
- 原文档中的示例负载用于说明工具用途；当前实现只保证编译、加载和事件骨架可用，不保证示例输出逐行一致。

## 部署与权限

只需拷贝 `./filetop` 与 `.output/filetop.bpf.o` 两个文件到目标设备，二者同名配对，
不依赖 Python、BCC 或其他工具的 BPF 对象。内核缺少 BTF 时使用：

```
./filetop --btf filetop.bpf.o
```

加载 BPF 程序通常需要 root 权限或 `CAP_BPF`/`CAP_PERFMON` 等 capability。
等待事件使用阻塞式 `perf_buffer__poll` 或定时睡眠，空闲时不会占用处理器；
收到 `SIGINT`/`SIGTERM` 后会卸载探针并正常退出。
