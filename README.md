# memleak 批量用户态分配统计工具

基于 libbpf uprobe 的嵌入式用户态内存泄漏排查工具。可同时观测多个进程对 `malloc`、`calloc`、`realloc`、`free`（以及可用的 `posix_memalign`、`memalign`）的调用，按进程聚合统计，并通过连续快照给出疑似泄漏提示。

## BCC 工具移植集合

除 `memleak` 外，工程还包含从 `D:\work\ebpf\bcc-master\tools` 移植的 101 个 libbpf 工具。`memleak` 已单独实现，不在该集合中；`.sh`、`.lua` 包装脚本和 `*_example.txt` 文档也不在范围内。

- 工具清单与分组见 `tools_manifest.md`，共 101 项，按原 Python 文件名命名；每个工具的用法、挂载点、输出字段、部署方式以及原 BCC `*_example.txt` 的演示节选见同目录下的 `<工具名>-readme.md`。
- 用户态与 BPF 代码的公共逻辑集中在 `bcc_tools_common.h`、`bcc_tools_common.bpf.h`、`bcc_tool_runner.h`；`bcc_tools_config.h` 按编译期工具名选择描述与默认挂载点。
- 每个工具按 `memleak` 的格式拆为两个源文件：`src/<工具名>.c`（用户态）与 `src/<工具名>.bpf.c`（BPF 程序），与 `memleak.c` / `memleak.bpf.c` 一致。Makefile 用同一套规则编译出同名可执行文件与 `.output/<工具名>.bpf.o`。
- 所有工具共用参数 `-p/--pid`（PID 过滤，0 表示不过滤）、`-i/--interval`（间隔秒数）、`-b/--btf`（目标 BTF 文件）、`-h/--help`；事件输出为空格分隔的单调时间戳、PID、进程名、四个工具特定数值与两段字符串。
- 本阶段验收口径为编译成功；各工具的挂载点、字段解释与输出格式仍需在 arm64 设备运行时按原 BCC 文档精调。

## 构建

工程默认配置为 aarch64 交叉编译 + 静态链接：

```sh
cd /home/zp/libbpf-bootstrap/myebpf/src
make clean
make ARCH=arm64
```

`ARCH=arm64` 用于让 BPF 代码按目标架构生成寄存器访问；如果直接在 aarch64 目标机上原生构建，可省略。构建产物为：

- 当前目录的静态二进制 `memleak`
- `.output/memleak.bpf.o`：含 BTF 的 BPF 目标文件
- 当前目录的 101 个移植工具可执行文件（工具名见 `tools_manifest.md`）
- `.output/<工具名>.bpf.o`：每个工具同名配对的 BPF 目标文件

部署到目标设备时需要把二进制与同名 BPF 对象一起带上。后者通过 `--btf` 使用，用于目标内核没有内核 BTF 的场景。只部署单个工具时，只需该工具二进制与同名 `.bpf.o`，不依赖其他工具的对象文件。可在构建目录执行 `sh tests/check_tools.sh` 校验 101 组产物是否齐全。

## 运行

挂载 uprobe 需要 root 或 `CAP_BPF`/`CAP_PERFMON` 等能力：

```sh
sudo ./memleak --interval 2 --max-allocs 65536
sudo ./memleak --pid 1234,5678 --interval 1
sudo ./memleak --name app1,app2 --libc /lib/aarch64-linux-gnu/libc.so.6

# 指定 CSV 输出目录（默认 /var）
sudo ./memleak --output-dir /var/log --btf /tmp/memleak.bpf.o --libc /lib/libc.so.6

# 目标内核缺少 /sys/kernel/btf/vmlinux 时（例如嵌入式设备）
sudo cp .output/memleak.bpf.o /tmp/memleak.bpf.o
sudo ./memleak --btf /tmp/memleak.bpf.o --libc /lib/libc.so.6 --interval 1
```

参数说明：

- `--pid, -p`：只观测指定 PID（逗号分隔）；不指定则观测所有使用目标 libc 的进程。
- `--name, -n`：只观测 comm 名称匹配的进程（逗号分隔，精确匹配 `/proc/<pid>/comm`）。
- `--interval, -i`：快照间隔秒数，默认 2。
- `--max-allocs, -m`：最多跟踪的存活分配记录数，默认 65536；超过后继续统计调用次数并累加 `dropped`。
- `--libc, -l`：要挂载的 libc 文件路径；默认从当前进程映射或常见路径自动探测。
- `--btf, -b`：当目标内核缺少 `/sys/kernel/btf/vmlinux` 时，指定随工具携带的 BPF 目标 ELF 文件（例如 `/tmp/memleak.bpf.o`）作为 target BTF。
- `--output-dir, -o`：CSV 输出目录，默认 `/var`；文件名带时间戳 `memleak-stats-YYYYMMDD-HHMMSS.log`，每 12 小时新建一个，详见下面 “CSV 输出” 一节。
- `--help, -h`：显示帮助。

按 Ctrl-C 退出。

## CSV 输出

每次快照除了打印到 stdout，还会以 CSV 追加到带时间戳的文件 `<output-dir>/memleak-stats-YYYYMMDD-HHMMSS.log`：

- 目录通过 `--output-dir` 配置，默认 `/var`，因此默认文件路径形如 `/var/memleak-stats-20261127-080000.log`。
- 每个文件首次创建时写入一行表头，之后每次快照只追加数据行，不覆盖旧数据。
- **新建文件**：每满 12 小时（从当前文件首次创建时算起），关闭当前文件并以新的时间戳为名创建下一个文件，新文件重新写表头。没有固定入口文件，单个文件不会无限增长。切换时机在 stderr 打印一行 `CSV rotated: now writing ...`。
- 默认 `/var` 通常需要 root 写权限（工具本身已要求 root 或相应 capability）；若目录不存在或不可写，工具打印一次警告并继续运行，stdout 快照与采集不受影响。

表头字段及含义：

| 字段 | 含义 |
| --- | --- |
| `timestamp` | 快照时间，本地时间 `YYYY-MM-DD HH:MM:SS` |
| `snapshot` | 快照序号，从 1 开始递增 |
| `pid` | 进程号 |
| `comm` | 进程名，双引号包裹，内部双引号转义为两个 |
| `alloc_calls` | 分配函数调用次数 |
| `free_calls` | 释放函数调用次数 |
| `alloc_ok` | 成功分配次数 |
| `alloc_fail` | 失败的分配次数 |
| `alloc_bytes` | 累计分配字节数 |
| `free_bytes` | 累计释放字节数 |
| `live_bytes` | 当前存活分配字节数 |
| `live_allocs` | 当前存活分配记录数 |
| `unmatched_free` | 未匹配到已登记分配的释放次数 |
| `dropped` | 因 map 容量上限被丢弃的分配登记次数 |
| `hint` | 疑似泄漏标记，取值为 `LEAK?` 或空 |

每个被观测进程在每次快照中对应一行；`hint` 列与 stdout 的 `HINT` 列使用同一次判定结果。

## BTF 依赖与 `--btf`

libbpf 加载带 BTF 的 BPF 对象时，需要一份 **target BTF** 来完成 CO-RE 重定位。正常情况下它读取当前运行内核的：

```sh
ls -l /sys/kernel/btf/vmlinux
```

- 文件存在：不需要 `--btf`，直接运行即可。
- 文件不存在（内核未开启 `CONFIG_DEBUG_INFO_BTF`）：加载会失败并报：

  ```text
  libbpf: kernel BTF is missing at '/sys/kernel/btf/vmlinux'
  libbpf: Error loading vmlinux BTF: -3
  ```

  此时必须通过 `--btf` 指定构建时生成的 BPF ELF 文件。

部署方式：

```sh
# 在构建机上
scp .output/memleak.bpf.o user@device:/tmp/memleak.bpf.o

# 在设备上
sudo ./memleak --btf /tmp/memleak.bpf.o --libc /lib/libc.so.6
```

注意：

- `--btf` 要指向 **ELF 格式的 BPF 目标文件**（`memleak.bpf.o`），不是裸 BTF 文件；裸 BTF 会报 `failed to get EHDR`。
- 这个 BTF 是编译时的类型信息，相当于假定目标内核的 `struct pt_regs` 等结构体布局与编译环境一致。当前 aarch64 设备已验证可用；若目标内核布局差异很大，需要从设备内核提取真实 BTF 后再通过 `--btf` 传入。

## 快照字段

| 字段 | 含义 |
| --- | --- |
| `PID` / `COMM` | 进程号与进程名 |
| `ALLOC` | 分配函数调用次数 |
| `FREE` | 释放函数调用次数 |
| `ALLOC_B` | 累计成功分配字节数 |
| `LIVE_B` | 当前存活分配字节数（按已跟踪的分配计算） |
| `LIVE_N` | 当前存活分配记录数 |
| `FAIL` | 失败的分配次数 |
| `UNMATCH` | 未匹配到已登记分配的释放次数 |
| `DROP` | 因 map 容量上限被丢弃的分配登记次数 |
| `HINT` | 疑似泄漏标记 |

当某进程的 `LIVE_B` 或 `LIVE_N` 在连续三次快照中持续增长时，`HINT` 列显示 `LEAK?`。这只是趋势线索，不代表精确定位到泄漏点。

## 测试负载

所有测试程序与脚本都放在 `src/tests/` 目录下。

`tests/test_memleak.sh` 可生成正常分配、持续增长、`realloc` 等负载：

```sh
cd tests
./test_memleak.sh normal 100
./test_memleak.sh leak 1000
./test_memleak.sh realloc 1000
```

脚本会打印生成的测试进程 PID，进程保持运行，便于在另一个终端观察 `memleak` 快照。

另外提供两个更简单的测试程序，源码为 `tests/leak_test.c` 和 `tests/normal_test.c`。它们必须**动态链接**，这样才会调用 `/lib/libc.so.6` 并被 uprobe 命中：

```sh
# 构建机上交叉编译
cd tests
aarch64-linux-gnu-gcc -O0 -g leak_test.c -o leak_test
aarch64-linux-gnu-gcc -O0 -g normal_test.c -o normal_test

# 设备上运行（另一个终端观察 memleak）
/tmp/normal_test   # 每 10ms 分配/释放 1KB，LIVE_B 应保持在 0 附近
/tmp/leak_test     # 每 20ms 分配 1KB 且不释放，LIVE_B 持续增长并出现 LEAK?
```

### 精确计数用例

若需要逐条核对 `malloc`/`free` 的调用次数，用 `tests/precise_leak.c`（异常）和 `tests/precise_normal.c`（正常）。两者启动后先延迟 20 秒等待 memleak 挂载，然后**每秒恰好调用一次 1024 字节的 malloc，共 20 次**；正常用例每次紧接着 free。程序全程用 `write()` 输出，避免 stdio 隐式分配污染计数。

```sh
# 构建机上交叉编译
cd tests
aarch64-linux-gnu-gcc -O0 -g precise_leak.c -o precise_leak
aarch64-linux-gnu-gcc -O0 -g precise_normal.c -o precise_normal

# 终端 1：先启动 memleak，按进程名精确过滤
sudo ./memleak --btf /tmp/memleak.bpf.o --libc /lib/libc.so.6 --interval 1 --name precise_leak

# 终端 2：再启动用例，等待 20s 延迟 + 20s 分配
/tmp/precise_leak
```

按 `comm` 名称过滤时注意：`--name` 是精确匹配内核截断后的 `/proc/<pid>/comm`（最多 15 字符），这里两个名字 `precise_leak` / `precise_normal` 都在限制内。运行结束后期望统计：

| 用例 | ALLOC | FREE | ALLOC_B | LIVE_B | LIVE_N |
| --- | --- | --- | --- | --- | --- |
| `precise_leak` | 20 | 0 | 20480 | 20480 | 20 |
| `precise_normal` | 20 | 20 | 20480 | 0 | 0 |

若计数严格等于上表，说明探针挂载与聚合统计准确；多出的调用通常来自被测程序自身的 stdio 或 libc 内部分配。

## 已知限制

- 只挂载 libc 的分配符号；glibc ifunc/内部调用或应用自实现分配器可能绕过探针。
- 静态链接应用内部的分配器不会被观测。
- 不覆盖 C++ `new/delete`、内核态分配，也不采集调用栈。
- 目标内核缺少 `/sys/kernel/btf/vmlinux` 时必须使用 `--btf`，详见上面的 “BTF 依赖与 `--btf`” 一节。
- 分配速率过高时可能达到 `allocs` map 上限；此时快照中的 `dropped` 会增长，存活统计不再完整。
- `posix_memalign`/`memalign` 等符号在目标 libc 中缺失时会被跳过并在启动时提示，不影响其他函数采集。
- CSV 每 12 小时新建一个文件，异常掉电不保证最后一行已落盘；历史文件不会自动删除，磁盘占用需外部监控。
- CSV 输出目录必须已存在且可写，工具不会自动创建目录；失败时只警告并降级为 stdout 输出。
