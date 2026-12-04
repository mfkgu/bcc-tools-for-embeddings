# ext4dist 使用说明

## 用途

ext4 操作延迟分布

本工具由 BCC 的同名工具移植而来，用户态实现位于 `ext4dist.c`，BPF 程序位于
`ext4dist.bpf.c`，构建方式与项目中的 `memleak` 完全一致。

## 构建

在 `src/` 目录下执行：

```
make clean && make ARCH=arm64
```

构建产物：

- `./ext4dist`：aarch64 静态链接的可执行文件
- `.output/ext4dist.bpf.o`：带 BTF 的 BPF 目标文件，随工具一起部署

构建机需要 aarch64 交叉工具链、clang（BPF target）、bpftool以及静态
`libbpf.a`/`libelf.a`/`libz.a`。

## 用法

```
./ext4dist [选项]
```

### 通用选项

- `-p PID`, `--pid PID`：只观测指定 PID；`0` 或省略表示不过滤。
- `-i SEC`, `--interval SEC`：输出或快照间隔秒数，范围 1～3600。
- `-b PATH`, `--btf PATH`：目标内核缺少 BTF 时，指定随工具分发的 BPF 目标文件。
- `-h`, `--help`：打印帮助信息。

### 本工具的挂载点

- 挂载类型：内核函数入口探针（kprobe）
- 目标：ext4_file_open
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

以下内容摘自原 BCC 工具目录的 `ext4dist_example.txt`，用于说明该工具解决的问题、
典型负载、演示命令、示例输出以及字段含义。完整原文位于：

```
D:\work\ebpf\bcc-master\tools\ext4dist_example.txt
```

```text
Demonstrations of ext4dist, the Linux eBPF/bcc version.


ext4dist traces ext4 reads, writes, opens, and fsyncs, and summarizes their
latency as a power-of-2 histogram. For example:

# ./ext4dist 
Tracing ext4 operation latency... Hit Ctrl-C to end.
^C

operation = 'read'
     usecs               : count     distribution
         0 -> 1          : 1210     |****************************************|
         2 -> 3          : 126      |****                                    |
         4 -> 7          : 376      |************                            |
         8 -> 15         : 86       |**                                      |
        16 -> 31         : 9        |                                        |
        32 -> 63         : 47       |*                                       |
        64 -> 127        : 6        |                                        |
       128 -> 255        : 24       |                                        |
       256 -> 511        : 137      |****                                    |
       512 -> 1023       : 66       |**                                      |
      1024 -> 2047       : 13       |                                        |
      2048 -> 4095       : 7        |                                        |
      4096 -> 8191       : 13       |                                        |
      8192 -> 16383      : 3        |                                        |

operation = 'write'
     usecs               : count     distribution
         0 -> 1          : 0        |                                        |
         2 -> 3          : 0        |                                        |
         4 -> 7          : 0        |                                        |
         8 -> 15         : 75       |****************************************|
        16 -> 31         : 5        |**                                      |

operation = 'open'
     usecs               : count     distribution
         0 -> 1          : 1278     |****************************************|
         2 -> 3          : 40       |*                                       |
         4 -> 7          : 4        |                                        |
         8 -> 15         : 1        |                                        |
        16 -> 31         : 1        |                                        |

This output shows a bi-modal distribution for read latency, with a faster
mode of less than 7 microseconds, and a slower mode of between 256 and 1023
microseconds. The count column shows how many events fell into that latency
range. It's likely that the faster mode was a hit from the in-memory file
system cache, and the slower mode is a read from a storage device (disk).

This "latency" is measured from when the operation was issued from the VFS
interface to the file system, to when it completed. This spans everything:
block device I/O (disk I/O), file system CPU cycles, file system locks, run
queue latency, etc. This is a better measure of the latency suffered by
applications reading from the file system than measuring this down at the
block device interface.

Note that this only traces the common file system operations previously
listed: other file system operations (eg, inode operations including
getattr()) are not traced.


An optional interval and a count can be provided, as well as -m to show the
distributions in milliseconds. For example:

# ./ext4dist -m 1 5
Tracing ext4 operation latency... Hit Ctrl-C to end.

10:19:00:

operation = 'read'
     msecs               : count     distribution
         0 -> 1          : 576      |****************************************|
         2 -> 3          : 5        |                                        |
         4 -> 7          : 6        |                                        |
         8 -> 15         : 13       |                                        |
        16 -> 31         : 17       |*                                       |
        32 -> 63         : 5        |                                        |
        64 -> 127        : 1        |                                        |

operation = 'write'
     msecs               : count     distribution
         0 -> 1          : 20       |****************************************|

operation = 'open'
     msecs               : count     distribution
         0 -> 1          : 346      |****************************************|

10:19:01:

operation = 'read'
     msecs               : count     distribution
         0 -> 1          : 584      |****************************************|
         2 -> 3          : 10       |                                        |
         4 -> 7          : 11       |                                        |
         8 -> 15         : 16       |*                                       |
        16 -> 31         : 6        |                                        |
        32 -> 63         : 4        |                                        |
        64 -> 127        : 2        |                                        |
       128 -> 255        : 1        |                                        |

operation = 'write'
     msecs               : count     distribution
         0 -> 1          : 20       |****************************************|

operation = 'open'
     msecs               : count     distribution
         0 -> 1          : 336      |****************************************|

10:19:02:

operation = 'read'
     msecs               : count     distribution
         0 -> 1          : 678      |****************************************|
         2 -> 3          : 7        |                                        |
         4 -> 7          : 9        |                                        |
         8 -> 15         : 25       |*                                       |
        16 -> 31         : 10       |                                        |
        32 -> 63         : 3        |                                        |

operation = 'write'
     msecs               : count     distribution
         0 -> 1          : 19       |****************************************|
         2 -> 3          : 1        |**                                      |

operation = 'open'
     msecs               : count     distribution
         0 -> 1          : 390      |****************************************|

10:19:03:

operation = 'read'
     msecs               : count     distribution
         0 -> 1          : 567      |****************************************|
         2 -> 3          : 7        |                                        |
         4 -> 7          : 9        |                                        |
         8 -> 15         : 20       |*                                       |
        16 -> 31         : 15       |*                                       |
        32 -> 63         : 5        |                                        |
        64 -> 127        : 2        |                                        |

operation = 'write'
     msecs               : count     distribution
         0 -> 1          : 20       |****************************************|

operation = 'open'
     msecs               : count     distribution
         0 -> 1          : 417      |****************************************|

10:19:04:
[...] 原文更长，完整内容请查看上方路径
```

### 与原 BCC 版本的差异

- 原文档中的专用选项（例如 `-x`、`-T`、`-t`、`-n`、按正则过滤等）在当前移植版本中尚未全部实现；当前统一提供 `-p`、`-i`、`-b`、`-h` 四个通用选项。
- 原文档输出列与当前通用事件字段尚未一一对应；在 arm64 设备上验证时，需要按上述示例逐项核对并补齐字段含义。
- 原文档中的示例负载用于说明工具用途；当前实现只保证编译、加载和事件骨架可用，不保证示例输出逐行一致。

## 部署与权限

只需拷贝 `./ext4dist` 与 `.output/ext4dist.bpf.o` 两个文件到目标设备，二者同名配对，
不依赖 Python、BCC 或其他工具的 BPF 对象。内核缺少 BTF 时使用：

```
./ext4dist --btf ext4dist.bpf.o
```

加载 BPF 程序通常需要 root 权限或 `CAP_BPF`/`CAP_PERFMON` 等 capability。
等待事件使用阻塞式 `perf_buffer__poll` 或定时睡眠，空闲时不会占用处理器；
收到 `SIGINT`/`SIGTERM` 后会卸载探针并正常退出。
