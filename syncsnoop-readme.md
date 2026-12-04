# syncsnoop 使用说明

## 用途

sync 族系统调用事件

本工具由 BCC 的同名工具移植而来，用户态实现位于 `syncsnoop.c`，BPF 程序位于
`syncsnoop.bpf.c`，构建方式与项目中的 `memleak` 完全一致。

## 构建

在 `src/` 目录下执行：

```
make clean && make ARCH=arm64
```

构建产物：

- `./syncsnoop`：aarch64 静态链接的可执行文件
- `.output/syncsnoop.bpf.o`：带 BTF 的 BPF 目标文件，随工具一起部署

构建机需要 aarch64 交叉工具链、clang（BPF target）、bpftool以及静态
`libbpf.a`/`libelf.a`/`libz.a`。

## 用法

```
./syncsnoop [选项]
```

### 通用选项

- `-p PID`, `--pid PID`：只观测指定 PID；`0` 或省略表示不过滤。
- `-i SEC`, `--interval SEC`：输出或快照间隔秒数，范围 1～3600。
- `-b PATH`, `--btf PATH`：目标内核缺少 BTF 时，指定随工具分发的 BPF 目标文件。
- `-h`, `--help`：打印帮助信息。

### 本工具的挂载点

- 挂载类型：内核函数入口探针（kprobe）
- 目标：ksys_sync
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

以下内容摘自原 BCC 工具目录的 `syncsnoop_example.txt`，用于说明该工具解决的问题、
典型负载、演示命令、示例输出以及字段含义。完整原文位于：

```
D:\work\ebpf\bcc-master\tools\syncsnoop_example.txt
```

```text
Demonstrations of syncsnoop, the Linux eBPF/bcc version.

This program traces calls to the kernel sync(),fsync(),fdatasync(),syncfs(),
sync_file_range(),msync() routine, with basic timestamps:

$ sudo ./syncsnoop.py
TIME(s)            COMM             CALL
1173253.856512000  worker           fdatasync
1173253.858791000  worker           fdatasync
1173260.193706000  sync             sync
1173261.478894000  syncfs           syncfs
1173264.231075000  fsync            fsync
1173264.297788000  fsync            fdatasync
1173266.303600000  fdatasync        fsync
1173266.372047000  fdatasync        fdatasync
1173284.063700000  worker           fdatasync
1173284.089607000  worker           fdatasync
1173288.229822000  mkfs.ext4        fsync
1173288.304501000  mkfs.ext4        fsync
1173288.308225000  mkfs.ext4        fsync
1173288.315048000  mkfs.ext4        fsync
1173304.818227000  worker           fdatasync
1173304.885796000  worker           fdatasync
1173304.890055000  worker           fdatasync
1173304.893487000  worker           fdatasync
1173305.351074000  worker           fdatasync
1173305.359278000  worker           fdatasync
1173314.272416000  worker           fdatasync
1173314.301972000  worker           fdatasync
1173315.065319000  journal-offline  fsync
1173315.065367000  journal-offline  fsync
1173315.107918000  journal-offline  fsync
1173315.117972000  journal-offline  fsync
1173330.613072000  vim              fsync
1173337.763989000  vim              fsync
1173343.513054000  vim              fsync
1173344.479574000  worker           fdatasync
1173344.484815000  worker           fdatasync
1173345.040061000  systemd-journal  fsync
1173374.477736000  vim              fsync
1173374.688049000  worker           fdatasync
1173374.696112000  worker           fdatasync
1173391.717910000  vim              fsync
1173400.458152000  vim              fsync
1173404.895497000  worker           fdatasync
1173404.920379000  worker           fdatasync
1173404.946869000  worker           fdatasync
1173416.849539000  vim              fsync
1173422.885377000  vim              fsync
1173427.481849000  sync_file_range  sync_file_range
1173435.104840000  worker           fdatasync
1173435.131895000  worker           fdatasync
1173435.158102000  worker           fdatasync
1173449.246568000  vim              fsync
^C

This can be useful to identify that sync(),fsync(),fdatasync(),syncfs(),
sync_file_range(),msync() is being called, and its frequency.
```

### 与原 BCC 版本的差异

- 原文档中的专用选项（例如 `-x`、`-T`、`-t`、`-n`、按正则过滤等）在当前移植版本中尚未全部实现；当前统一提供 `-p`、`-i`、`-b`、`-h` 四个通用选项。
- 原文档输出列与当前通用事件字段尚未一一对应；在 arm64 设备上验证时，需要按上述示例逐项核对并补齐字段含义。
- 原文档中的示例负载用于说明工具用途；当前实现只保证编译、加载和事件骨架可用，不保证示例输出逐行一致。

## 部署与权限

只需拷贝 `./syncsnoop` 与 `.output/syncsnoop.bpf.o` 两个文件到目标设备，二者同名配对，
不依赖 Python、BCC 或其他工具的 BPF 对象。内核缺少 BTF 时使用：

```
./syncsnoop --btf syncsnoop.bpf.o
```

加载 BPF 程序通常需要 root 权限或 `CAP_BPF`/`CAP_PERFMON` 等 capability。
等待事件使用阻塞式 `perf_buffer__poll` 或定时睡眠，空闲时不会占用处理器；
收到 `SIGINT`/`SIGTERM` 后会卸载探针并正常退出。
