# dcsnoop 使用说明

## 用途

目录项缓存查找事件

本工具由 BCC 的同名工具移植而来，用户态实现位于 `dcsnoop.c`，BPF 程序位于
`dcsnoop.bpf.c`，构建方式与项目中的 `memleak` 完全一致。

## 构建

在 `src/` 目录下执行：

```
make clean && make ARCH=arm64
```

构建产物：

- `./dcsnoop`：aarch64 静态链接的可执行文件
- `.output/dcsnoop.bpf.o`：带 BTF 的 BPF 目标文件，随工具一起部署

构建机需要 aarch64 交叉工具链、clang（BPF target）、bpftool以及静态
`libbpf.a`/`libelf.a`/`libz.a`。

## 用法

```
./dcsnoop [选项]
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

以下内容摘自原 BCC 工具目录的 `dcsnoop_example.txt`，用于说明该工具解决的问题、
典型负载、演示命令、示例输出以及字段含义。完整原文位于：

```
D:\work\ebpf\bcc-master\tools\dcsnoop_example.txt
```

```text
Demonstrations of dcsnoop, the Linux eBPF/bcc version.


dcsnoop traces directory entry cache (dcache) lookups, and can be used for
further investigation beyond dcstat(8). The output is likely verbose, as
dcache lookups are likely frequent. By default, only failed lookups are shown.
For example:

# ./dcsnoop.py 
TIME(s)     PID    COMM             T FILE
0.002837    1643   snmpd            M net/dev
0.002852    1643   snmpd            M 1643
0.002856    1643   snmpd            M net
0.002863    1643   snmpd            M dev
0.002952    1643   snmpd            M net/if_inet6
0.002964    1643   snmpd            M if_inet6
0.003180    1643   snmpd            M net/ipv4/neigh/eth0/retrans_time_ms
0.003192    1643   snmpd            M ipv4/neigh/eth0/retrans_time_ms
0.003197    1643   snmpd            M neigh/eth0/retrans_time_ms
0.003203    1643   snmpd            M eth0/retrans_time_ms
0.003206    1643   snmpd            M retrans_time_ms
0.003245    1643   snmpd            M ipv6/neigh/eth0/retrans_time_ms
0.003249    1643   snmpd            M neigh/eth0/retrans_time_ms
0.003252    1643   snmpd            M eth0/retrans_time_ms
0.003255    1643   snmpd            M retrans_time_ms
0.003287    1643   snmpd            M conf/eth0/forwarding
0.003292    1643   snmpd            M eth0/forwarding
0.003295    1643   snmpd            M forwarding
0.003326    1643   snmpd            M base_reachable_time_ms
[...]

I ran a drop caches at the same time as executing this tool. The output shows
the processes, the type of event ("T" column: M == miss, R == reference),
and the filename for the dcache lookup.

The way the dcache is currently implemented, each component of a path is
checked in turn. The first line, showing "net/dev" from snmp, will be a lookup
for "net" in a directory (that isn't shown here). If it finds "net", it will
then lookup "dev" inside net. You can see this sequence a little later,
starting at time 0.003180, where a pathname is being searched
directory by directory.


The -a option will show all lookups, although be warned, the output will be
very verbose. For example:

# ./dcsnoop
TIME(s)     PID    COMM             T FILE
0.000000    20279  dcsnoop.py       M p_lookup_fast
0.000010    20279  dcsnoop.py       M enable
0.000013    20279  dcsnoop.py       M id
0.000015    20279  dcsnoop.py       M filter
0.000017    20279  dcsnoop.py       M trigger
0.000019    20279  dcsnoop.py       M format
0.006148    20279  dcsnoop.py       R sys/kernel/debug/tracing/trace_pipe
0.006158    20279  dcsnoop.py       R kernel/debug/tracing/trace_pipe
0.006161    20279  dcsnoop.py       R debug/tracing/trace_pipe
0.006164    20279  dcsnoop.py       R tracing/trace_pipe
0.006166    20279  dcsnoop.py       R trace_pipe
0.015900    1643   snmpd            R proc/sys/net/ipv6/conf/lo/forwarding
0.015901    1643   snmpd            R sys/net/ipv6/conf/lo/forwarding
0.015901    1643   snmpd            R net/ipv6/conf/lo/forwarding
0.015902    1643   snmpd            R ipv6/conf/lo/forwarding
0.015903    1643   snmpd            R conf/lo/forwarding
0.015904    1643   snmpd            R lo/forwarding
0.015905    1643   snmpd            M lo/forwarding
0.015908    1643   snmpd            R forwarding
0.015909    1643   snmpd            M forwarding
0.015937    1643   snmpd            R proc/sys/net/ipv6/neigh/lo/base_reachable_time_ms
0.015937    1643   snmpd            R sys/net/ipv6/neigh/lo/base_reachable_time_ms
0.015938    1643   snmpd            R net/ipv6/neigh/lo/base_reachable_time_ms
0.015939    1643   snmpd            R ipv6/neigh/lo/base_reachable_time_ms
0.015940    1643   snmpd            R neigh/lo/base_reachable_time_ms
0.015941    1643   snmpd            R lo/base_reachable_time_ms
0.015941    1643   snmpd            R base_reachable_time_ms
0.015943    1643   snmpd            M base_reachable_time_ms
0.043569    1876   supervise        M 20281
0.043573    1886   supervise        M 20280
0.043582    1886   supervise        R supervise/status.new
[...]


USAGE message:

# ./dcsnoop.py -h
usage: dcsnoop.py [-h] [-a]

Trace directory entry cache (dcache) lookups

optional arguments:
  -h, --help  show this help message and exit
  -a, --all   trace all lookups (default is fails only)

examples:
    ./dcsnoop           # trace failed dcache lookups
    ./dcsnoop -a        # trace all dcache lookups
```

### 与原 BCC 版本的差异

- 原文档中的专用选项（例如 `-x`、`-T`、`-t`、`-n`、按正则过滤等）在当前移植版本中尚未全部实现；当前统一提供 `-p`、`-i`、`-b`、`-h` 四个通用选项。
- 原文档输出列与当前通用事件字段尚未一一对应；在 arm64 设备上验证时，需要按上述示例逐项核对并补齐字段含义。
- 原文档中的示例负载用于说明工具用途；当前实现只保证编译、加载和事件骨架可用，不保证示例输出逐行一致。

## 部署与权限

只需拷贝 `./dcsnoop` 与 `.output/dcsnoop.bpf.o` 两个文件到目标设备，二者同名配对，
不依赖 Python、BCC 或其他工具的 BPF 对象。内核缺少 BTF 时使用：

```
./dcsnoop --btf dcsnoop.bpf.o
```

加载 BPF 程序通常需要 root 权限或 `CAP_BPF`/`CAP_PERFMON` 等 capability。
等待事件使用阻塞式 `perf_buffer__poll` 或定时睡眠，空闲时不会占用处理器；
收到 `SIGINT`/`SIGTERM` 后会卸载探针并正常退出。
