# nfsdist 使用说明

## 用途

NFS 操作延迟分布

本工具由 BCC 的同名工具移植而来，用户态实现位于 `nfsdist.c`，BPF 程序位于
`nfsdist.bpf.c`，构建方式与项目中的 `memleak` 完全一致。

## 构建

在 `src/` 目录下执行：

```
make clean && make ARCH=arm64
```

构建产物：

- `./nfsdist`：aarch64 静态链接的可执行文件
- `.output/nfsdist.bpf.o`：带 BTF 的 BPF 目标文件，随工具一起部署

构建机需要 aarch64 交叉工具链、clang（BPF target）、bpftool以及静态
`libbpf.a`/`libelf.a`/`libz.a`。

## 用法

```
./nfsdist [选项]
```

### 通用选项

- `-p PID`, `--pid PID`：只观测指定 PID；`0` 或省略表示不过滤。
- `-i SEC`, `--interval SEC`：输出或快照间隔秒数，范围 1～3600。
- `-b PATH`, `--btf PATH`：目标内核缺少 BTF 时，指定随工具分发的 BPF 目标文件。
- `-h`, `--help`：打印帮助信息。

### 本工具的挂载点

- 挂载类型：内核函数入口探针（kprobe）
- 目标：nfs_file_open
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

以下内容摘自原 BCC 工具目录的 `nfsdist_example.txt`，用于说明该工具解决的问题、
典型负载、演示命令、示例输出以及字段含义。完整原文位于：

```
D:\work\ebpf\bcc-master\tools\nfsdist_example.txt
```

```text
Demonstrations of nfsdist, the Linux eBPF/bcc version.

nfsdist traces NFS reads, writes, opens, and getattr, and summarizes their
latency as a power-of-2 histogram. For example:


./nfsdist.py

Tracing NFS operation latency... Hit Ctrl-C to end.

operation = read
     usecs               : count     distribution
         0 -> 1          : 4        |                                        |
         2 -> 3          : 0        |                                        |
         4 -> 7          : 0        |                                        |
         8 -> 15         : 7107     |**************                          |
        16 -> 31         : 19864    |****************************************|
        32 -> 63         : 1494     |***                                     |
        64 -> 127        : 491      |                                        |
       128 -> 255        : 1810     |***                                     |
       256 -> 511        : 6356     |************                            |
       512 -> 1023       : 4860     |*********                               |
      1024 -> 2047       : 3070     |******                                  |
      2048 -> 4095       : 1853     |***                                     |
      4096 -> 8191       : 921      |*                                       |
      8192 -> 16383      : 122      |                                        |
     16384 -> 32767      : 15       |                                        |
     32768 -> 65535      : 5        |                                        |
     65536 -> 131071     : 2        |                                        |
    131072 -> 262143     : 1        |                                        |

operation = write
     usecs               : count     distribution
         0 -> 1          : 0        |                                        |
         2 -> 3          : 0        |                                        |
         4 -> 7          : 0        |                                        |
         8 -> 15         : 1        |                                        |
        16 -> 31         : 0        |                                        |
        32 -> 63         : 9        |                                        |
        64 -> 127        : 19491    |****************************************|
       128 -> 255        : 3064     |******                                  |
       256 -> 511        : 940      |*                                       |
       512 -> 1023       : 365      |                                        |
      1024 -> 2047       : 312      |                                        |
      2048 -> 4095       : 119      |                                        |
      4096 -> 8191       : 31       |                                        |
      8192 -> 16383      : 84       |                                        |
     16384 -> 32767      : 31       |                                        |
     32768 -> 65535      : 5        |                                        |
     65536 -> 131071     : 3        |                                        |
    131072 -> 262143     : 0        |                                        |
    262144 -> 524287     : 1        |                                        |

operation = getattr
     usecs               : count     distribution
         0 -> 1          : 27       |****************************************|
         2 -> 3          : 2        |**                                      |
         4 -> 7          : 3        |****                                    |
         8 -> 15         : 0        |                                        |
        16 -> 31         : 0        |                                        |
        32 -> 63         : 0        |                                        |
        64 -> 127        : 0        |                                        |
       128 -> 255        : 0        |                                        |
       256 -> 511        : 2        |**                                      |
       512 -> 1023       : 2        |**                                      |

operation = open
     usecs               : count     distribution
         0 -> 1          : 0        |                                        |
         2 -> 3          : 0        |                                        |
         4 -> 7          : 0        |                                        |
         8 -> 15         : 0        |                                        |
        16 -> 31         : 0        |                                        |
        32 -> 63         : 0        |                                        |
        64 -> 127        : 0        |                                        |
       128 -> 255        : 0        |                                        |
       256 -> 511        : 2        |****************************************|


In this example you can see that the read traffic is rather bi-modal, with about
26K reads falling within 8 - 30 usecs and about 18K reads spread between 128 -
8191 usecs. Write traffic is largely clustered in the 64 - 127 usecs bracket.
The faster read traffic is probably coming from a filesystem cache and the slower
traffic from disk. The reason why the writes are so consistently fast is because
this example test was run on a couple of VM's and I believe the hypervisor was
caching all the write traffic to memory.

This "latency" is measured from when the operation was issued from the VFS
interface to the file system, to when it completed. This spans everything:
RPC latency, network latency, file system CPU cycles, file system locks, run
queue latency, etc. This is a better measure of the latency suffered by
applications reading from a NFS share and can better expose problems
experienced by NFS clients.

Note that this only traces the common NFS operations (read, write, open and
getattr). I chose to include getattr as a significant percentage of NFS
traffic end up being getattr calls and are a good indicator of problems
with an NFS server.

An optional interval and a count can be provided, as well as -m to show the
distributions in milliseconds. For example:

./nfsdist -m 1 5
Tracing NFS operation latency... Hit Ctrl-C to end.

11:02:39:

operation = write
     msecs               : count     distribution
         0 -> 1          : 1        |                                        |
         2 -> 3          : 24       |********                                |
         4 -> 7          : 114      |****************************************|
         8 -> 15         : 9        |***                                     |
        16 -> 31         : 1        |                                        |
        32 -> 63         : 1        |                                        |

11:02:40:

operation = write
     msecs               : count     distribution
         0 -> 1          : 0        |                                        |
         2 -> 3          : 11       |***                                     |
         4 -> 7          : 111      |****************************************|
         8 -> 15         : 13       |****                                    |
        16 -> 31         : 1        |                                        |

11:02:41:

operation = write
     msecs               : count     distribution
         0 -> 1          : 0        |                                        |
         2 -> 3          : 21       |******                                  |
         4 -> 7          : 137      |****************************************|
         8 -> 15         : 3        |                                        |

This shows a write workload, with writes hovering primarily in the 4-7ms range.

USAGE message:


./nfsdist -h
usage: nfsdist.py [-h] [-T] [-m] [-p PID] [interval] [count]

Summarize NFS operation latency

positional arguments:
  interval            output interval, in seconds
  count               number of outputs

optional arguments:
[...] 原文更长，完整内容请查看上方路径
```

### 与原 BCC 版本的差异

- 原文档中的专用选项（例如 `-x`、`-T`、`-t`、`-n`、按正则过滤等）在当前移植版本中尚未全部实现；当前统一提供 `-p`、`-i`、`-b`、`-h` 四个通用选项。
- 原文档输出列与当前通用事件字段尚未一一对应；在 arm64 设备上验证时，需要按上述示例逐项核对并补齐字段含义。
- 原文档中的示例负载用于说明工具用途；当前实现只保证编译、加载和事件骨架可用，不保证示例输出逐行一致。

## 部署与权限

只需拷贝 `./nfsdist` 与 `.output/nfsdist.bpf.o` 两个文件到目标设备，二者同名配对，
不依赖 Python、BCC 或其他工具的 BPF 对象。内核缺少 BTF 时使用：

```
./nfsdist --btf nfsdist.bpf.o
```

加载 BPF 程序通常需要 root 权限或 `CAP_BPF`/`CAP_PERFMON` 等 capability。
等待事件使用阻塞式 `perf_buffer__poll` 或定时睡眠，空闲时不会占用处理器；
收到 `SIGINT`/`SIGTERM` 后会卸载探针并正常退出。
