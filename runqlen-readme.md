# runqlen 使用说明

## 用途

运行队列长度采样

本工具由 BCC 的同名工具移植而来，用户态实现位于 `runqlen.c`，BPF 程序位于
`runqlen.bpf.c`，构建方式与项目中的 `memleak` 完全一致。

## 构建

在 `src/` 目录下执行：

```
make clean && make ARCH=arm64
```

构建产物：

- `./runqlen`：aarch64 静态链接的可执行文件
- `.output/runqlen.bpf.o`：带 BTF 的 BPF 目标文件，随工具一起部署

构建机需要 aarch64 交叉工具链、clang（BPF target）、bpftool以及静态
`libbpf.a`/`libelf.a`/`libz.a`。

## 用法

```
./runqlen [选项]
```

### 通用选项

- `-p PID`, `--pid PID`：只观测指定 PID；`0` 或省略表示不过滤。
- `-i SEC`, `--interval SEC`：输出或快照间隔秒数，范围 1～3600。
- `-b PATH`, `--btf PATH`：目标内核缺少 BTF 时，指定随工具分发的 BPF 目标文件。
- `-h`, `--help`：打印帮助信息。

### 本工具的挂载点

- 挂载类型：内核函数入口探针（kprobe）
- 目标：finish_task_switch.isra.0（目标内核未导出未加后缀符号，沿用 runqlat 的 fallback）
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

以下内容摘自原 BCC 工具目录的 `runqlen_example.txt`，用于说明该工具解决的问题、
典型负载、演示命令、示例输出以及字段含义。完整原文位于：

```
D:\work\ebpf\bcc-master\tools\runqlen_example.txt
```

```text
Demonstrations of runqlen, the Linux eBPF/bcc version.


This program summarizes scheduler queue length as a histogram, and can also
show run queue occupancy. It works by sampling the run queue length on all
CPUs at 99 Hertz.

As an example, here is an idle system:

# ./runqlen.py
Sampling run queue length... Hit Ctrl-C to end.
^C
     runqlen       : count     distribution
        0          : 1776     |****************************************|

This shows a zero run queue length each time it was sampled.

And now a heavily loaded system:

# ./runqlen.py
Sampling run queue length... Hit Ctrl-C to end.
^C
     runqlen       : count     distribution
        0          : 1068     |****************************************|
        1          : 642      |************************                |
        2          : 369      |*************                           |
        3          : 183      |******                                  |
        4          : 104      |***                                     |
        5          : 42       |*                                       |
        6          : 13       |                                        |
        7          : 2        |                                        |
        8          : 1        |                                        |

Now there is often threads queued, with one sample reaching a queue length
of 8. This will cause run queue latency, which can be measured by the bcc
runqlat tool.


Here's an example of an issue that runqlen can identify. Starting with the
system-wide summary:

# ./runqlen.py 
Sampling run queue length... Hit Ctrl-C to end.
^C
     runqlen       : count     distribution
        0          : 1209     |****************************************|
        1          : 372      |************                            |
        2          : 73       |**                                      |
        3          : 3        |                                        |
        4          : 1        |                                        |
        5          : 0        |                                        |
        6          : 0        |                                        |
        7          : 237      |*******                                 |

This shows there is often a run queue length of 7. Now using the -C option to
see per-CPU histograms:

# ./runqlen.py -C
Sampling run queue length... Hit Ctrl-C to end.
^C

cpu = 0
     runqlen       : count     distribution
        0          : 257      |****************************************|
        1          : 64       |*********                               |
        2          : 5        |                                        |
        3          : 0        |                                        |
        4          : 0        |                                        |
        5          : 0        |                                        |
        6          : 1        |                                        |

cpu = 1
     runqlen       : count     distribution
        0          : 226      |****************************************|
        1          : 90       |***************                         |
        2          : 11       |*                                       |

cpu = 2
     runqlen       : count     distribution
        0          : 264      |****************************************|
        1          : 52       |*******                                 |
        2          : 8        |*                                       |
        3          : 1        |                                        |
        4          : 0        |                                        |
        5          : 0        |                                        |
        6          : 1        |                                        |
        7          : 0        |                                        |
        8          : 1        |                                        |

cpu = 3
     runqlen       : count     distribution
        0          : 0        |                                        |
        1          : 0        |                                        |
        2          : 0        |                                        |
        3          : 0        |                                        |
        4          : 0        |                                        |
        5          : 0        |                                        |
        6          : 0        |                                        |
        7          : 327      |****************************************|

cpu = 4
     runqlen       : count     distribution
        0          : 255      |****************************************|
        1          : 63       |*********                               |
        2          : 9        |*                                       |

cpu = 5
     runqlen       : count     distribution
        0          : 244      |****************************************|
        1          : 78       |************                            |
        2          : 3        |                                        |
        3          : 2        |                                        |

cpu = 6
     runqlen       : count     distribution
        0          : 253      |****************************************|
        1          : 66       |**********                              |
        2          : 6        |                                        |
        3          : 1        |                                        |
        4          : 1        |                                        |

cpu = 7
     runqlen       : count     distribution
        0          : 243      |****************************************|
        1          : 74       |************                            |
        2          : 6        |                                        |
        3          : 1        |                                        |
        4          : 0        |                                        |
        5          : 1        |                                        |
        6          : 2        |                                        |

The run queue length of 7 is isolated to CPU 3. It was caused by CPU binding
(taskset). This can sometimes happen by applications that try to auto-bind
to CPUs, leaving other CPUs idle while work is queued.


runqlat accepts an interval and a count. For example, with -T for timestamps:

# ./runqlen.py -T 1 5
Sampling run queue length... Hit Ctrl-C to end.

19:51:34
     runqlen       : count     distribution
        0          : 635      |****************************************|
        1          : 142      |********                                |
        2          : 13       |                                        |
        3          : 0        |                                        |
        4          : 1        |                                        |

19:51:35
[...] 原文更长，完整内容请查看上方路径
```

### 与原 BCC 版本的差异

- 原文档中的专用选项（例如 `-x`、`-T`、`-t`、`-n`、按正则过滤等）在当前移植版本中尚未全部实现；当前统一提供 `-p`、`-i`、`-b`、`-h` 四个通用选项。
- 原文档输出列与当前通用事件字段尚未一一对应；在 arm64 设备上验证时，需要按上述示例逐项核对并补齐字段含义。
- 原文档中的示例负载用于说明工具用途；当前实现只保证编译、加载和事件骨架可用，不保证示例输出逐行一致。

## 部署与权限

只需拷贝 `./runqlen` 与 `.output/runqlen.bpf.o` 两个文件到目标设备，二者同名配对，
不依赖 Python、BCC 或其他工具的 BPF 对象。内核缺少 BTF 时使用：

```
./runqlen --btf runqlen.bpf.o
```

加载 BPF 程序通常需要 root 权限或 `CAP_BPF`/`CAP_PERFMON` 等 capability。
等待事件使用阻塞式 `perf_buffer__poll` 或定时睡眠，空闲时不会占用处理器；
收到 `SIGINT`/`SIGTERM` 后会卸载探针并正常退出。
