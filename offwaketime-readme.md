# offwaketime 使用说明

## 用途

唤醒延迟与 off-CPU 时间

本工具由 BCC 的同名工具移植而来，用户态实现位于 `offwaketime.c`，BPF 程序位于
`offwaketime.bpf.c`，构建方式与项目中的 `memleak` 完全一致。

## 构建

在 `src/` 目录下执行：

```
make clean && make ARCH=arm64
```

构建产物：

- `./offwaketime`：aarch64 静态链接的可执行文件
- `.output/offwaketime.bpf.o`：带 BTF 的 BPF 目标文件，随工具一起部署

构建机需要 aarch64 交叉工具链、clang（BPF target）、bpftool以及静态
`libbpf.a`/`libelf.a`/`libz.a`。

## 用法

```
./offwaketime [选项]
```

### 通用选项

- `-p PID`, `--pid PID`：只观测指定 PID；`0` 或省略表示不过滤。
- `-i SEC`, `--interval SEC`：输出或快照间隔秒数，范围 1～3600。
- `-b PATH`, `--btf PATH`：目标内核缺少 BTF 时，指定随工具分发的 BPF 目标文件。
- `-h`, `--help`：打印帮助信息。

### 本工具的挂载点

- 挂载类型：内核函数入口探针（kprobe）
- 目标：try_to_wake_up、schedule
- tracepoint/USDT provider：无
- 说明：BCC 原工具只有 kprobe（try_to_wake_up 与 finish_task_switch/schedule），没有 tracepoint；这里保留 kprobe 以贴近原语义。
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

以下内容摘自原 BCC 工具目录的 `offwaketime_example.txt`，用于说明该工具解决的问题、
典型负载、演示命令、示例输出以及字段含义。完整原文位于：

```
D:\work\ebpf\bcc-master\tools\offwaketime_example.txt
```

```text
Demonstrations of offwaketime, the Linux eBPF/bcc version.


This program shows kernel stack traces and task names that were blocked and
"off-CPU", along with the stack traces and task names for the threads that woke
them, and the total elapsed time from when they blocked to when they were woken
up.  This combines the summaries from both the offwaketime and wakeuptime tools.
The time measurement will be very similar to off-CPU time, however, off-CPU time
may include a little extra time spent waiting on a run queue to be scheduled.
The combined stacks, task names, and total time is summarized in kernel context
for efficiency, using an eBPF map.

The output summary will further help you identify reasons why threads
were blocking, and quantify the time from when they were blocked to woken up.
This spans all types of blocking activity: disk I/O, network I/O, locks, page
faults, swapping, sleeping, involuntary context switches, etc.

Here is some sample output from a 5 second trace, truncated to highlight several
stack pairs:

# ./offwaketime 5
Tracing blocked time (us) by kernel off-CPU and waker stack for 5 secs.

[...]

    waker:           swapper/0
    ffffffff8137897c blk_mq_complete_request
    ffffffff81378930 __blk_mq_complete_request
    ffffffff81378793 blk_mq_end_request
    ffffffff813778b9 blk_mq_free_request
    ffffffff8137782d __blk_mq_free_request
    ffffffff8137bc57 blk_mq_put_tag
    ffffffff8137b2c7 bt_clear_tag
    ffffffff810b54d9 __wake_up
    ffffffff810b5462 __wake_up_common
    ffffffff810b5b12 autoremove_wake_function
    -                -
    ffffffff81785085 schedule
    ffffffff81787e16 schedule_timeout
    ffffffff81784634 __sched_text_start
    ffffffff8137b839 bt_get
    ffffffff8137bbf7 blk_mq_get_tag
    ffffffff8137761b __blk_mq_alloc_request
    ffffffff81379442 blk_mq_map_request
    ffffffff8137a445 blk_sq_make_request
    ffffffff8136ebc3 generic_make_request
    ffffffff8136ed07 submit_bio
    ffffffff81225adf submit_bh_wbc
    ffffffff81225b42 submit_bh
    ffffffff812721e0 __ext4_get_inode_loc
    ffffffff812751dd ext4_iget
    ffffffff81275c90 ext4_iget_normal
    ffffffff8127f45b ext4_lookup
    ffffffff811f94ed lookup_real
    ffffffff811fad43 __lookup_hash
    ffffffff811fc3fb walk_component
    ffffffff811fd050 link_path_walk
    target:          cksum
        56529

[...]

    waker:           swapper/1
    ffffffff81475cf0 xen_evtchn_do_upcall
    ffffffff81473e83 __xen_evtchn_do_upcall
    ffffffff814766f7 evtchn_2l_handle_events
    ffffffff810cb0c2 generic_handle_irq
    ffffffff810cf1ca handle_percpu_irq
    ffffffff810cb9c8 handle_irq_event_percpu
    ffffffff8100b9e1 xen_timer_interrupt
    ffffffff810dfba8 hrtimer_interrupt
    ffffffff810df494 __hrtimer_run_queues
    ffffffff810df082 hrtimer_wakeup
    -                -
    ffffffff81785085 schedule
    ffffffff817880bf do_nanosleep
    ffffffff810e003d hrtimer_nanosleep
    ffffffff810e018c sys_nanosleep
    ffffffff81789076 entry_SYSCALL_64_fastpath
    target:          vmstat
        3000331

[...]

    waker:           swapper/0
    ffffffff81378930 __blk_mq_complete_request
    ffffffff8137875a blk_mq_end_request
    ffffffff8136f157 blk_update_request
    ffffffff8136836f bio_endio
    ffffffff812ba709 mpage_end_io
    ffffffff81176af9 unlock_page
    ffffffff810b5781 __wake_up_bit
    ffffffff810b54d9 __wake_up
    ffffffff810b5462 __wake_up_common
    ffffffff810b5b7e wake_bit_function
    -                -
    ffffffff81785085 schedule
    ffffffff81787e16 schedule_timeout
    ffffffff81784634 __sched_text_start
    ffffffff8178586b bit_wait_io
    ffffffff8178563e __wait_on_bit_lock
    ffffffff8117616e __lock_page_killable
    ffffffff81177fce generic_file_read_iter
    ffffffff811ef9c7 __vfs_read
    ffffffff811f0206 vfs_read
    ffffffff811f0eb6 sys_read
    ffffffff81789076 entry_SYSCALL_64_fastpath
    target:          cksum
        4334521

[...]

    waker:           kworker/u16:2
    ffffffff8178940f ret_from_fork
    ffffffff81092979 kthread
    ffffffff8108caeb worker_thread
    ffffffff8108c80a process_one_work
    ffffffff81496df5 flush_to_ldisc
    ffffffff81494424 n_tty_receive_buf2
    ffffffff814939fd n_tty_receive_buf_common
    ffffffff810b54d9 __wake_up
    ffffffff810b5462 __wake_up_common
    ffffffff812037b6 pollwake
    -                -
    ffffffff81785085 schedule
    ffffffff81788234 schedule_hrtimeout_range_clock
    ffffffff81788253 schedule_hrtimeout_range
    ffffffff812035d4 poll_schedule_timeout
    ffffffff8120402a do_select
    ffffffff812042f0 core_sys_select
    ffffffff8120449b sys_select
    ffffffff81789076 entry_SYSCALL_64_fastpath
    target:          sshd
        6530897

[...]

    waker:           swapper/0
    ffffffff81475cf0 xen_evtchn_do_upcall
    ffffffff81473e83 __xen_evtchn_do_upcall
    ffffffff814766f7 evtchn_2l_handle_events
    ffffffff810cb0c2 generic_handle_irq
    ffffffff810cf1ca handle_percpu_irq
    ffffffff810cb9c8 handle_irq_event_percpu
    ffffffff8100b9e1 xen_timer_interrupt
    ffffffff810dfba8 hrtimer_interrupt
    ffffffff810df494 __hrtimer_run_queues
    ffffffff810df082 hrtimer_wakeup
    -                -
    ffffffff81785085 schedule
[...] 原文更长，完整内容请查看上方路径
```

### 与原 BCC 版本的差异

- 原文档中的专用选项（例如 `-x`、`-T`、`-t`、`-n`、按正则过滤等）在当前移植版本中尚未全部实现；当前统一提供 `-p`、`-i`、`-b`、`-h` 四个通用选项。
- 原文档输出列与当前通用事件字段尚未一一对应；在 arm64 设备上验证时，需要按上述示例逐项核对并补齐字段含义。
- 原文档中的示例负载用于说明工具用途；当前实现只保证编译、加载和事件骨架可用，不保证示例输出逐行一致。

## 部署与权限

只需拷贝 `./offwaketime` 与 `.output/offwaketime.bpf.o` 两个文件到目标设备，二者同名配对，
不依赖 Python、BCC 或其他工具的 BPF 对象。内核缺少 BTF 时使用：

```
./offwaketime --btf offwaketime.bpf.o
```

加载 BPF 程序通常需要 root 权限或 `CAP_BPF`/`CAP_PERFMON` 等 capability。
等待事件使用阻塞式 `perf_buffer__poll` 或定时睡眠，空闲时不会占用处理器；
收到 `SIGINT`/`SIGTERM` 后会卸载探针并正常退出。
