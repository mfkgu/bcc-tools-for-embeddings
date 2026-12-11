# tcplife 使用说明

## 用途

TCP 连接生命周期

本工具由 BCC 的同名工具移植而来，用户态实现位于 `tcplife.c`，BPF 程序位于
`tcplife.bpf.c`，构建方式与项目中的 `memleak` 完全一致。

## 构建

在 `src/` 目录下执行：

```
make clean && make ARCH=arm64
```

构建产物：

- `./tcplife`：aarch64 静态链接的可执行文件
- `.output/tcplife.bpf.o`：带 BTF 的 BPF 目标文件，随工具一起部署

构建机需要 aarch64 交叉工具链、clang（BPF target）、bpftool以及静态
`libbpf.a`/`libelf.a`/`libz.a`。

## 用法

```
./tcplife [选项]
```

### 通用选项

- `-p PID`, `--pid PID`：只观测指定 PID；`0` 或省略表示不过滤。
- `-i SEC`, `--interval SEC`：输出或快照间隔秒数，范围 1～3600。
- `-b PATH`, `--btf PATH`：目标内核缺少 BTF 时，指定随工具分发的 BPF 目标文件。
- `-h`, `--help`：打印帮助信息。

### 本工具的挂载点

- 挂载类型：静态 tracepoint
- 目标：inet_sock_set_state
- tracepoint/USDT provider：sock
- 说明：BCC 优先 sock:inet_sock_set_state tracepoint，退回 tcp_set_state kprobe；这里修正原先误写的 tcp/tcp_set_state。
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

以下内容摘自原 BCC 工具目录的 `tcplife_example.txt`，用于说明该工具解决的问题、
典型负载、演示命令、示例输出以及字段含义。完整原文位于：

```
D:\work\ebpf\bcc-master\tools\tcplife_example.txt
```

```text
Demonstrations of tcplife, the Linux BPF/bcc version.


tcplife summarizes TCP sessions that open and close while tracing. For example:

# ./tcplife
PID   COMM       LADDR           LPORT RADDR           RPORT TX_KB RX_KB MS
22597 recordProg 127.0.0.1       46644 127.0.0.1       28527     0     0 0.23
3277  redis-serv 127.0.0.1       28527 127.0.0.1       46644     0     0 0.28
22598 curl       100.66.3.172    61620 52.205.89.26    80        0     1 91.79
22604 curl       100.66.3.172    44400 52.204.43.121   80        0     1 121.38
22624 recordProg 127.0.0.1       46648 127.0.0.1       28527     0     0 0.22
3277  redis-serv 127.0.0.1       28527 127.0.0.1       46648     0     0 0.27
22647 recordProg 127.0.0.1       46650 127.0.0.1       28527     0     0 0.21
3277  redis-serv 127.0.0.1       28527 127.0.0.1       46650     0     0 0.26
[...]

This caught a program, "recordProg" making a few short-lived TCP connections
to "redis-serv", lasting about 0.25 milliseconds each connection. A couple of
"curl" sessions were also traced, connecting to port 80, and lasting 91 and 121
milliseconds.

This tool is useful for workload characterisation and flow accounting:
identifying what connections are happening, with the bytes transferred.


Process names are truncated to 10 characters. By using the wide option, -w,
the column width becomes 16 characters. The IP address columns are also wider
to fit IPv6 addresses:

# ./tcplife -w
PID   COMM             IP LADDR                      LPORT RADDR                      RPORT  TX_KB  RX_KB MS
26315 recordProgramSt  4  127.0.0.1                  44188 127.0.0.1                  28527      0      0 0.21
3277  redis-server     4  127.0.0.1                  28527 127.0.0.1                  44188      0      0 0.26
26320 ssh              6  fe80::8a3:9dff:fed5:6b19   22440 fe80::8a3:9dff:fed5:6b19   22         1      1 457.52
26321 sshd             6  fe80::8a3:9dff:fed5:6b19   22    fe80::8a3:9dff:fed5:6b19   22440      1      1 458.69
26341 recordProgramSt  4  127.0.0.1                  44192 127.0.0.1                  28527      0      0 0.27
3277  redis-server     4  127.0.0.1                  28527 127.0.0.1                  44192      0      0 0.32


In this example, I uploaded a 10 Mbyte file to the server, and then downloaded
it again, using scp:

# ./tcplife
PID   COMM       LADDR           LPORT RADDR           RPORT TX_KB RX_KB MS
7715  recordProg 127.0.0.1       50894 127.0.0.1       28527     0     0 0.25
3277  redis-serv 127.0.0.1       28527 127.0.0.1       50894     0     0 0.30
7619  sshd       100.66.3.172    22    100.127.64.230  63033     5 10255 3066.79
7770  recordProg 127.0.0.1       50896 127.0.0.1       28527     0     0 0.20
3277  redis-serv 127.0.0.1       28527 127.0.0.1       50896     0     0 0.24
7793  recordProg 127.0.0.1       50898 127.0.0.1       28527     0     0 0.23
3277  redis-serv 127.0.0.1       28527 127.0.0.1       50898     0     0 0.27
7847  recordProg 127.0.0.1       50900 127.0.0.1       28527     0     0 0.24
3277  redis-serv 127.0.0.1       28527 127.0.0.1       50900     0     0 0.29
7870  recordProg 127.0.0.1       50902 127.0.0.1       28527     0     0 0.29
3277  redis-serv 127.0.0.1       28527 127.0.0.1       50902     0     0 0.30
7798  sshd       100.66.3.172    22    100.127.64.230  64925 10265     6 2176.15
[...]

You can see the 10 Mbytes received by sshd, and then later transmitted. Looks
like receive was slower (3.07 seconds) than transmit (2.18 seconds).


Timestamps can be added with -t:

# ./tcplife -t
TIME(s)   PID   COMM       LADDR           LPORT RADDR           RPORT TX_KB RX_KB MS
0.000000  5973  recordProg 127.0.0.1       47986 127.0.0.1       28527     0     0 0.25
0.000059  3277  redis-serv 127.0.0.1       28527 127.0.0.1       47986     0     0 0.29
1.022454  5996  recordProg 127.0.0.1       47988 127.0.0.1       28527     0     0 0.23
1.022513  3277  redis-serv 127.0.0.1       28527 127.0.0.1       47988     0     0 0.27
2.044868  6019  recordProg 127.0.0.1       47990 127.0.0.1       28527     0     0 0.24
2.044924  3277  redis-serv 127.0.0.1       28527 127.0.0.1       47990     0     0 0.28
3.069136  6042  recordProg 127.0.0.1       47992 127.0.0.1       28527     0     0 0.22
3.069204  3277  redis-serv 127.0.0.1       28527 127.0.0.1       47992     0     0 0.28

This shows that the recordProg process was connecting once per second.

There's also a -T for HH:MM:SS formatted times.


There's a comma separated values mode, -s. Here it is with both -t and -T
timestamps:

# ./tcplife -stT
TIME,TIME(s),PID,COMM,IP,LADDR,LPORT,RADDR,RPORT,TX_KB,RX_KB,MS
23:39:38,0.000000,7335,recordProgramSt,4,127.0.0.1,48098,127.0.0.1,28527,0,0,0.26
23:39:38,0.000064,3277,redis-server,4,127.0.0.1,28527,127.0.0.1,48098,0,0,0.32
23:39:39,1.025078,7358,recordProgramSt,4,127.0.0.1,48100,127.0.0.1,28527,0,0,0.25
23:39:39,1.025141,3277,redis-server,4,127.0.0.1,28527,127.0.0.1,48100,0,0,0.30
23:39:41,2.040949,7381,recordProgramSt,4,127.0.0.1,48102,127.0.0.1,28527,0,0,0.24
23:39:41,2.041011,3277,redis-server,4,127.0.0.1,28527,127.0.0.1,48102,0,0,0.29
23:39:42,3.067848,7404,recordProgramSt,4,127.0.0.1,48104,127.0.0.1,28527,0,0,0.30
23:39:42,3.067914,3277,redis-server,4,127.0.0.1,28527,127.0.0.1,48104,0,0,0.35
[...]


There are options for filtering on local and remote ports. Here is filtering
on local ports 22 and 80:

# ./tcplife.py -L 22,80
PID   COMM       LADDR           LPORT RADDR           RPORT TX_KB RX_KB MS
8301  sshd       100.66.3.172    22    100.127.64.230  58671     3     3 1448.52
[...]


USAGE:

# ./tcplife.py -h
usage: tcplife.py [-h] [-T] [-t] [-w] [-s] [-p PID] [-L LOCALPORT]
                  [-D REMOTEPORT] [-4 | -6]

Trace the lifespan of TCP sessions and summarize

optional arguments:
  -h, --help            show this help message and exit
  -T, --time            include time column on output (HH:MM:SS)
  -t, --timestamp       include timestamp on output (seconds)
  -w, --wide            wide column output (fits IPv6 addresses)
  -s, --csv             comma separated values output
  -p PID, --pid PID     trace this PID only
  -L LOCALPORT, --localport LOCALPORT
                        comma-separated list of local ports to trace.
  -D REMOTEPORT, --remoteport REMOTEPORT
                        comma-separated list of remote ports to trace.
  -4, --ipv4            trace IPv4 family only
  -6, --ipv6            trace IPv6 family only

examples:
    ./tcplife           # trace all TCP connect()s
    ./tcplife -t        # include time column (HH:MM:SS)
    ./tcplife -w        # wider columns (fit IPv6)
    ./tcplife -stT      # csv output, with times & timestamps
    ./tcplife -p 181    # only trace PID 181
    ./tcplife -L 80     # only trace local port 80
    ./tcplife -L 80,81  # only trace local ports 80 and 81
    ./tcplife -D 80     # only trace remote port 80
    ./tcplife -4        # only trace IPv4 family
    ./tcplife -6        # only trace IPv6 family
```

### 与原 BCC 版本的差异

- 原文档中的专用选项（例如 `-x`、`-T`、`-t`、`-n`、按正则过滤等）在当前移植版本中尚未全部实现；当前统一提供 `-p`、`-i`、`-b`、`-h` 四个通用选项。
- 原文档输出列与当前通用事件字段尚未一一对应；在 arm64 设备上验证时，需要按上述示例逐项核对并补齐字段含义。
- 原文档中的示例负载用于说明工具用途；当前实现只保证编译、加载和事件骨架可用，不保证示例输出逐行一致。

## 部署与权限

只需拷贝 `./tcplife` 与 `.output/tcplife.bpf.o` 两个文件到目标设备，二者同名配对，
不依赖 Python、BCC 或其他工具的 BPF 对象。内核缺少 BTF 时使用：

```
./tcplife --btf tcplife.bpf.o
```

加载 BPF 程序通常需要 root 权限或 `CAP_BPF`/`CAP_PERFMON` 等 capability。
等待事件使用阻塞式 `perf_buffer__poll` 或定时睡眠，空闲时不会占用处理器；
收到 `SIGINT`/`SIGTERM` 后会卸载探针并正常退出。
