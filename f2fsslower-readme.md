# f2fsslower 使用说明

## 用途

f2fs 慢操作

本工具由 BCC 的同名工具移植而来，用户态实现位于 `f2fsslower.c`，BPF 程序位于
`f2fsslower.bpf.c`，构建方式与项目中的 `memleak` 完全一致。

## 构建

在 `src/` 目录下执行：

```
make clean && make ARCH=arm64
```

构建产物：

- `./f2fsslower`：aarch64 静态链接的可执行文件
- `.output/f2fsslower.bpf.o`：带 BTF 的 BPF 目标文件，随工具一起部署

构建机需要 aarch64 交叉工具链、clang（BPF target）、bpftool以及静态
`libbpf.a`/`libelf.a`/`libz.a`。

## 用法

```
./f2fsslower [选项]
```

### 通用选项

- `-p PID`, `--pid PID`：只观测指定 PID；`0` 或省略表示不过滤。
- `-i SEC`, `--interval SEC`：输出或快照间隔秒数，范围 1～3600。
- `-b PATH`, `--btf PATH`：目标内核缺少 BTF 时，指定随工具分发的 BPF 目标文件。
- `-h`, `--help`：打印帮助信息。

### 本工具的挂载点

- 挂载类型：内核函数入口探针（kprobe）
- 目标：f2fs_file_open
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

以下内容摘自原 BCC 工具目录的 `f2fsslower_example.txt`，用于说明该工具解决的问题、
典型负载、演示命令、示例输出以及字段含义。完整原文位于：

```
D:\work\ebpf\bcc-master\tools\f2fsslower_example.txt
```

```text
Demonstrations of f2fsslower, the Linux eBPF/bcc version.
f2fsslower shows f2fs reads, writes, opens, and fsyncs, slower than a threshold.
For example:

# ./f2fsslower
Tracing f2fs operations slower than 10 ms
TIME     COMM           PID    T BYTES   OFF_KB   LAT(ms) FILENAME
07:20:43 StatStore      25169  S 0       0          22.23 com.happyelements.AndroidAnimal_
07:21:21 binder:912_3   912    R 131112  0          14.66 8.bin
07:21:40 LazyTaskWriter 912    S 0       0          28.05 112_task.xml.new
07:22:01 TaskSnapshotPe 912    S 0       0          21.47 112.proto.new
07:22:11 mobile_log_d.w 1048   W 262137  40198      11.06 main_log_2022_1205_071604.curf
07:22:15 binder:912_1A  912    R 131108  0          13.92 29.bin
07:22:18 LazyTaskWriter 912    S 0       0          28.64 112_task.xml.new
07:22:21 mobile_log_d.w 1048   W 262084  41478      11.88 main_log_2022_1205_071604.curf
07:22:26 LazyTaskWriter 912    S 0       0          27.75 112_task.xml.new
07:22:37 binder:912_17  912    R 131108  0          16.16 25.bin
07:22:39 LazyTaskWriter 912    S 0       0          22.53 112_task.xml.new
07:22:43 TaskSnapshotPe 912    S 0       0          19.32 112.proto.new
07:22:47 LazyTaskWriter 912    S 0       0          25.88 112_task.xml.new
07:22:57 LazyTaskWriter 912    S 0       0          20.77 112_task.xml.new
07:22:57 LazyTaskWriter 912    S 0       0          11.00 112_task.xml.new
07:23:06 LazyTaskWriter 912    S 0       0          21.36 112_task.xml.new
07:23:53 mobile_log_d.w 1048   W 262026  3026       10.28 main_log_2022_1205_072303.curf
07:24:05 s.AndroidAnima 17273  S 0       0          20.18 tbs_download_config.xml
07:24:20 GLThread 42    17273  S 0       0          32.27 Cocos2dxPrefsFile.xml
07:24:23 GLThread 42    17273  S 0       0          19.84 Cocos2dxPrefsFile.xml
07:24:32 GLThread 42    17273  S 0       0          20.27 Cocos2dxPrefsFile.xml
07:24:43 StatStore      17273  S 0       0          20.32 com.happyelements.AndroidAnimal_
07:24:51 StatStore      18046  S 0       0          16.82 com.happyelements.AndroidAnimal_
07:25:01 s.AndroidAnima 18046  S 0       0          19.61 com.happyelements.AndroidAnimal_
07:25:06 GLThread 42    18046  S 0       0          21.33 Cocos2dxPrefsFile.xml
07:25:18 GLThread 42    18046  S 0       0          19.98 Cocos2dxPrefsFile.xml
07:25:21 GLThread 42    18046  S 0       0          20.57 log_data_19.log
07:25:34 GLThread 42    18046  S 0       0          21.82 log_data_19.log
07:26:44 GLThread 42    18046  S 0       0          28.13 Cocos2dxPrefsFile.xml
07:29:02 GLThread 42    18046  S 0       0          26.31 Cocos2dxPrefsFile.xml
07:29:07 GLThread 42    18046  S 0       0          21.80 log_data_19.log
07:29:22 android.bg     912    S 0       0          23.04 mappings.new
07:30:11 GLThread 42    18046  S 0       0          27.54 Cocos2dxPrefsFile.xml
07:31:16 GLThread 42    18046  S 0       0          22.04 Cocos2dxPrefsFile.xml
07:31:59 android.bg     912    S 0       0          40.25 appops
07:32:35 GLThread 42    18046  S 0       0          25.72 log_data_19.log
07:33:50 GLThread 42    18046  S 0       0          20.86 log_data_19.log
07:35:33 GLThread 42    18046  S 0       0          21.47 log_data_19.log
07:35:47 GLThread 42    18046  S 0       0          28.71 Cocos2dxPrefsFile.xml
07:35:53 GLThread 42    18046  S 0       0          22.43 log_data_19.log
07:36:29 StatStore      18046  S 0       0          20.47 com.happyelements.AndroidAnimal_
07:36:37 LazyTaskWriter 912    S 0       0          22.53 114_task.xml.new
07:38:02 GLThread 42    18046  S 0       0          25.43 Cocos2dxPrefsFile.xml
07:39:42 GLThread 42    18046  R 30      118172     23.11 base.apk
07:39:47 GLThread 42    18046  S 0       0          21.28 log_data_19.log
07:40:45 GLThread 42    18046  S 0       0          20.56 log_data_19.log

This shows various system tasks reading from f2fs.
This "latency" is measured from when the operation was issued from the VFS
interface to the file system, to when it completed. This spans everything:
block device I/O (disk I/O), file system CPU cycles, file system locks, run
queue latency, etc. This is a better measure of the latency suffered by
applications reading from the file system than measuring this down at the
block device interface.

Note that this only traces the common file system operations previously
listed: other file system operations (eg, inode operations including
getattr()) are not traced.

The threshold can be provided as an argument. Eg, I/O slower than 1 ms:
# ./f2fsslower 1
Tracing f2fs operations slower than 1 ms
TIME     COMM           PID    T BYTES   OFF_KB   LAT(ms) FILENAME
03:21:58 mobile_log_d.w 1048   W 261969  15920       2.75 main_log_2022_1208_031540.curf
03:22:03 mobile_log_d.w 1048   W 247156  22098       1.47 adsp_0_log_2022_1208_030243.curf
03:22:04 mobile_log_d.w 1048   W 262019  16176       1.56 main_log_2022_1208_031540.curf
03:22:07 mobile_log_d.w 1048   W 262122  1930        1.62 radio_log_2022_1208_031907.curf
03:22:07 mobile_log_d.w 1048   W 262114  16432       2.63 main_log_2022_1208_031540.curf
03:22:09 mobile_log_d.w 1048   W 262036  16688       2.90 main_log_2022_1208_031540.curf
03:22:11 mobile_log_d.w 1048   W 262002  16944       2.87 main_log_2022_1208_031540.curf
03:22:12 GLThread 42    18046  S 0       0          26.64 Cocos2dxPrefsFile.xml
03:22:13 mobile_log_d.w 1048   W 262138  17200       2.85 main_log_2022_1208_031540.curf
03:22:13 mobile_log_d.w 1048   W 247156  22339       1.70 adsp_0_log_2022_1208_030243.curf
03:22:15 mobile_log_d.w 1048   W 262127  17456       2.76 main_log_2022_1208_031540.curf
03:22:17 GLThread 42    18046  S 0       0          20.30 log_data_19.log
03:22:18 mobile_log_d.w 1048   W 262132  17712       3.00 main_log_2022_1208_031540.curf
03:22:20 mobile_log_d.w 1048   W 262079  17968       2.88 main_log_2022_1208_031540.curf
03:22:23 mobile_log_d.w 1048   W 262037  18224       3.06 main_log_2022_1208_031540.curf
03:22:23 mobile_log_d.w 1048   W 250068  22581       1.54 adsp_0_log_2022_1208_030243.curf
03:22:23 mobile_log_d.w 1048   W 245760  22825       1.14 adsp_0_log_2022_1208_030243.curf
03:22:24 mobile_log_d.w 1048   W 261988  18480       3.17 main_log_2022_1208_031540.curf
03:22:26 mobile_log_d.w 1048   W 262096  18736       2.81 main_log_2022_1208_031540.curf
03:22:28 mobile_log_d.w 1048   W 262056  2186        2.78 radio_log_2022_1208_031907.curf
03:22:28 mobile_log_d.w 1048   W 261992  18991       2.69 main_log_2022_1208_031540.curf
03:22:30 mobile_log_d.w 1048   W 262030  19247       2.97 main_log_2022_1208_031540.curf
03:22:31 GLThread 42    18046  S 0       0          20.65 log_data_19.log
03:22:31 mobile_log_d.w 1048   W 262098  19503       2.95 main_log_2022_1208_031540.curf
03:22:33 mobile_log_d.w 1048   W 261680  19759       2.26 main_log_2022_1208_031540.curf
03:22:33 mobile_log_d.w 1048   W 242579  23065       1.50 adsp_0_log_2022_1208_030243.curf
03:22:33 mobile_log_d.w 1048   W 245760  23302       1.16 adsp_0_log_2022_1208_030243.curf
03:22:35 mobile_log_d.w 1048   W 262030  20015       2.84 main_log_2022_1208_031540.curf
03:22:37 mobile_log_d.w 1048   W 262011  20271       2.65 main_log_2022_1208_031540.curf
03:22:38 mobile_log_d.w 1048   W 262089  20526       1.48 main_log_2022_1208_031540.curf
03:22:39 mobile_log_d.w 1048   W 262127  20782       2.90 main_log_2022_1208_031540.curf
03:22:40 mobile_log_d.w 1048   W 262081  21038       3.29 main_log_2022_1208_031540.curf
03:22:41 mobile_log_d.w 1048   W 262069  21294       2.79 main_log_2022_1208_031540.curf
03:22:42 GLThread 42    18046  S 0       0          20.37 log_data_19.log
03:22:43 mobile_log_d.w 1048   W 261791  21550       3.30 main_log_2022_1208_031540.curf
03:22:43 mobile_log_d.w 1048   W 257177  23542       1.17 adsp_0_log_2022_1208_030243.curf
03:22:43 mobile_log_d.w 1048   W 245760  23793       1.19 adsp_0_log_2022_1208_030243.curf
03:22:44 mobile_log_d.w 1048   W 262102  21806       2.27 main_log_2022_1208_031540.curf
03:22:46 mobile_log_d.w 1048   W 167051  22062       1.74 main_log_2022_1208_031540.curf
03:22:46 mobile_log_d.w 1048   W 224792  2442        2.02 radio_log_2022_1208_031907.curf
03:22:48 mobile_log_d.w 1048   W 262090  22225       3.00 main_log_2022_1208_031540.curf
03:22:50 mobile_log_d.w 1048   W 262046  22481       3.89 main_log_2022_1208_031540.curf
03:22:51 mobile_log_d.w 1048   W 262088  22737       1.35 main_log_2022_1208_031540.curf
03:22:53 mobile_log_d.w 1048   W 262100  22993       2.82 main_log_2022_1208_031540.curf
03:22:53 mobile_log_d.w 1048   W 257957  24033       1.50 adsp_0_log_2022_1208_030243.curf

This time a cksum(1) command can be seen reading various files (from /usr/bin).

A threshold of 0 will trace all operations. Warning: the output will be
verbose, as it will include all file system cache hits.

# ./f2fsslower 0
Tracing f2fs operations
TIME     COMM           PID    T BYTES   OFF_KB   LAT(ms) FILENAME
05:56:41 f2fsslowertest 6802   O 0       0           0.01 utf_8.py
05:56:41 f2fsslowertest 6802   O 0       0           0.00 utf_8.pyc
05:56:41 f2fsslowertest 6802   R 1950    0           0.01 utf_8.pyc
05:56:41 f2fsslowertest 6802   R 0       1           0.00 utf_8.pyc
05:56:41 mobile_log_d.w 1048   W 262035  5842        2.70 main_log_2022_1208_055544.curf
05:56:42 GLThread 42    18046  R 30      45062       0.03 base.apk
05:56:42 GLThread 42    18046  R 90      45062       0.01 base.apk
05:56:44 mobile_log_d.w 1048   W 262027  6098        1.09 main_log_2022_1208_055544.curf
05:56:45 binder:1035_1  1035   R 2048    53764       0.04 base.apk
05:56:45 binder:1035_1  1035   R 2048    53766       0.01 base.apk
05:56:45 binder:1035_1  1035   R 2048    53768       0.01 base.apk
05:56:45 binder:1035_1  1035   R 2048    53770       0.01 base.apk
05:56:45 binder:1035_1  1035   R 2048    53772       0.01 base.apk
05:56:45 binder:1035_1  1035   R 2048    53774       0.00 base.apk
05:56:45 binder:1035_1  1035   R 2048    53776       0.00 base.apk
05:56:45 binder:1035_1  1035   R 2048    53778       0.00 base.apk
05:56:45 binder:1035_1  1035   R 2048    53780       0.00 base.apk
05:56:45 binder:1035_1  1035   R 2048    53782       0.00 base.apk
05:56:45 binder:1035_1  1035   R 2048    53784       0.00 base.apk
05:56:46 GLThread 42    18046  R 30      45062       0.03 base.apk
05:56:46 GLThread 42    18046  R 90      45062       0.01 base.apk
05:56:46 mobile_log_d.w 1048   W 233943  6354        2.51 main_log_2022_1208_055544.curf
05:56:46 mobile_log_d.w 1048   W 756     13956       0.32 events_log_2022_1123_004218.curf
05:56:46 mobile_log_d.w 1048   W 838     1690        0.08 sys_log_2022_1206_223338.curf
05:56:46 mobile_log_d.w 1048   W 0       4           0.02 crash_log_2022_1123_004218.curf
05:56:46 mobile_log_d.w 1048   W 223834  6553        1.39 radio_log_2022_1208_054728.curf
[...] 原文更长，完整内容请查看上方路径
```

### 与原 BCC 版本的差异

- 原文档中的专用选项（例如 `-x`、`-T`、`-t`、`-n`、按正则过滤等）在当前移植版本中尚未全部实现；当前统一提供 `-p`、`-i`、`-b`、`-h` 四个通用选项。
- 原文档输出列与当前通用事件字段尚未一一对应；在 arm64 设备上验证时，需要按上述示例逐项核对并补齐字段含义。
- 原文档中的示例负载用于说明工具用途；当前实现只保证编译、加载和事件骨架可用，不保证示例输出逐行一致。

## 部署与权限

只需拷贝 `./f2fsslower` 与 `.output/f2fsslower.bpf.o` 两个文件到目标设备，二者同名配对，
不依赖 Python、BCC 或其他工具的 BPF 对象。内核缺少 BTF 时使用：

```
./f2fsslower --btf f2fsslower.bpf.o
```

加载 BPF 程序通常需要 root 权限或 `CAP_BPF`/`CAP_PERFMON` 等 capability。
等待事件使用阻塞式 `perf_buffer__poll` 或定时睡眠，空闲时不会占用处理器；
收到 `SIGINT`/`SIGTERM` 后会卸载探针并正常退出。
