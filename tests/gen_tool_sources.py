#!/usr/bin/env python3
"""根据 tools_manifest.md 与 bcc_tools_config.h 生成每个工具独立的源文件。

本脚本是一次性迁移工具：它读取旧的参数化配置表，把 101 个工具逐个写成
src/<tool>.c。每个文件同时包含 BPF 端与用户态端代码，通过 __BPF_TARGET__
宏在两次编译中选择对应部分，从而做到“一个工具一个文件”，与 BCC 原目录
中每个工具一个脚本的组织方式一致。

生成完成后旧的 bcc_tools_config.h / bcc_generic_tool.* 不再需要。
"""
import re
from pathlib import Path

SRC = Path(__file__).resolve().parent.parent
MANIFEST = SRC / "tools_manifest.md"
CONFIG = SRC / "bcc_tools_config.h"

DEFAULTS = {
    "TOOL_DESC": '"libbpf 移植工具"',
    "TOOL_KIND": "BCC_ATTACH_KPROBE",
    "TOOL_TARGET": '"do_sys_openat2"',
    "TOOL_PROVIDER": "NULL",
    "TOOL_PATH": "NULL",
}


def parse_config():
    """解析旧配置表，返回 {工具名: {宏名: 值}}。"""
    result = {}
    current = None
    for line in CONFIG.read_text(encoding="utf-8").splitlines():
        m = re.match(r"#ifdef TOOL_([a-z0-9_]+)", line.strip())
        if m:
            current = m.group(1)
            result[current] = {}
            continue
        if current and line.strip() == "#endif":
            current = None
            continue
        if current:
            m = re.match(r"#define (TOOL_\w+)\s+(.+)$", line.strip())
            if m and m.group(1) in DEFAULTS:
                result[current][m.group(1)] = m.group(2).strip()
    return result


def tool_names():
    """从清单中读取 101 个工具名。"""
    return [
        m.group(1)
        for line in MANIFEST.read_text(encoding="utf-8").splitlines()
        for m in [re.match(r"^- ([a-z0-9_]+) ", line)]
        if m
    ]


BPF_PART = """/*
 * BPF 端：挂载点 {target}，类型 {kind}。
 * cfg map 保存用户态写入的 PID 过滤值；events map 输出共用事件结构。
 */
#include "vmlinux.h"
#include <bpf/bpf_helpers.h>
#include "../bcc_tools_common.bpf.h"

char LICENSE[] SEC("license") = "Dual BSD/GPL";

struct {{
\t__uint(type, BPF_MAP_TYPE_ARRAY);
\t__uint(max_entries, 1);
\t__type(key, __u32);
\t__type(value, __u32);
}} cfg SEC(".maps");

struct {{
\t__uint(type, BPF_MAP_TYPE_PERF_EVENT_ARRAY);
\t__uint(max_entries, 64);
\t__type(key, __u32);
\t__type(value, __u32);
}} events SEC(".maps");

/*
 * {tool} 的探针入口：按 PID 过滤后填充公共事件头，写入 perf buffer。
 * 本阶段只保证程序可编译可加载；字段语义将在 arm64 设备上按原工具精调。
 */
SEC("kprobe")
int BPF_KPROBE({tool}_probe)
{{
\tstruct bcc_tool_event event = {{}};

\tif (!bcc_cfg_pid_allowed(&cfg))
\t\treturn 0;
\tbcc_fill_header(&event.header, 0);
\tevent.a = bcc_current_tid();
\tbpf_probe_read_str(event.s1, sizeof(event.s1),
\t\t\t   (void *)(long)PT_REGS_PARM1(ctx));
\t(void)bcc_emit(ctx, &events, &event, sizeof(event));
\treturn 0;
}}
"""

USER_PART = """/*
 * 用户态端：使用 bcc_tool_runner.h 完成参数解析、skeleton 加载、探针挂载、
 * 阻塞等待与资源释放；本工具只声明自身的挂载点与描述。
 */
#include "bcc_tool_runner.h"
#include "{tool}.skel.h"

/* {tool} 的探针挂载描述，字段含义见 bcc_tool_runner.h。 */
static struct bcc_attach_spec {tool}_specs[] = {{
\t{{
\t\t.kind = {kind},
\t\t.prog = "{tool}_probe",
\t\t.target = {target},
\t\t.provider = {provider},
\t\t.path = {path},
\t\t.pid = -1,
\t}},
}};

/* {tool} 的工具配置：使用 perf buffer 消费事件。 */
static struct bcc_runner_cfg {tool}_cfg = {{
\t.name = "{tool}",
\t.description = {desc},
\t.specs = {tool}_specs,
\t.nspecs = 1,
\t.print_event = bcc_runner_print_event,
\t.print_ctx = NULL,
\t.snapshot = NULL,
\t.interval_sec = 1,
\t.use_perf = 1,
}};

BCC_TOOL_MAIN({tool}, &{tool}_cfg)
"""


def special_pidpersec():
    """pidpersec 已有专用 map 快照实现，单独生成其单文件版本。"""
    return """// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause
/*
 * pidpersec：每秒统计新建进程数量。
 *
 * 与其他工具一样，本文件同时包含 BPF 与用户态代码，由 Makefile 以
 * __BPF_TARGET__ 宏分别编译两次。BPF 侧在 sched_fork 入口原子自增；
 * 用户态每秒读取并清零计数器，输出与 BCC 原工具一致的快照行。
 */
#ifdef __BPF_TARGET__
#include "vmlinux.h"
#include <bpf/bpf_helpers.h>
#include "../bcc_tools_common.bpf.h"

char LICENSE[] SEC("license") = "Dual BSD/GPL";

struct {
\t__uint(type, BPF_MAP_TYPE_ARRAY);
\t__uint(max_entries, 1);
\t__type(key, __u32);
\t__type(value, __u32);
} cfg SEC(".maps");

struct {
\t__uint(type, BPF_MAP_TYPE_ARRAY);
\t__uint(max_entries, 1);
\t__type(key, __u32);
\t__type(value, __u64);
} counts SEC(".maps");

SEC("kprobe")
int BPF_KPROBE(pidpersec_fork)
{
\t__u32 key = 0;
\t__u64 *count;

\tif (!bcc_cfg_pid_allowed(&cfg))
\t\treturn 0;
\tcount = bpf_map_lookup_elem(&counts, &key);
\tif (count)
\t\t__sync_fetch_and_add(count, 1);
\treturn 0;
}
#else
#include "bcc_tool_runner.h"
#include "pidpersec.skel.h"

/* 读取并清空进程创建计数器，输出单行快照；ctx 未使用。 */
static int pidpersec_snapshot(struct bpf_object *obj, void *ctx)
{
\tstruct bpf_map *map = bpf_object__find_map_by_name(obj, "counts");
\ttime_t now = time(NULL);
\tstruct tm *tm = localtime(&now);
\tchar stamp[32];
\t__u32 key = 0;
\t__u64 count = 0, zero = 0;
\tint fd;

\t(void)ctx;
\tif (!map)
\t\treturn -1;
\tfd = bpf_map__fd(map);
\tif (bpf_map_lookup_elem(fd, &key, &count) < 0)
\t\treturn -1;
\tbpf_map_update_elem(fd, &key, &zero, BPF_ANY);
\tif (tm && strftime(stamp, sizeof(stamp), "%H:%M:%S", tm) > 0)
\t\tprintf("%s: PIDs/sec: %llu\\n", stamp, (unsigned long long)count);
\telse
\t\tprintf("PIDs/sec: %llu\\n", (unsigned long long)count);
\tfflush(stdout);
\treturn 0;
}

static struct bcc_attach_spec pidpersec_specs[] = {
\t{ BCC_ATTACH_KPROBE, "pidpersec_fork", "sched_fork", NULL, NULL, -1 },
};

static struct bcc_runner_cfg pidpersec_cfg = {
\t.name = "pidpersec",
\t.description = "每秒统计新建进程数量",
\t.specs = pidpersec_specs,
\t.nspecs = 1,
\t.print_event = NULL,
\t.print_ctx = NULL,
\t.snapshot = pidpersec_snapshot,
\t.interval_sec = 1,
\t.use_perf = 0,
};

BCC_TOOL_MAIN(pidpersec, &pidpersec_cfg)
#endif
"""


def main():
    configs = parse_config()
    names = tool_names()
    if len(names) != 101:
        raise SystemExit(f"工具数量错误：{len(names)}")
    for name in names:
        if name == "pidpersec":
            content = special_pidpersec()
        else:
            values = {
                short: configs.get(name, {}).get(key, default)
                for short, key, default in (
                    ("desc", "TOOL_DESC", DEFAULTS["TOOL_DESC"]),
                    ("kind", "TOOL_KIND", DEFAULTS["TOOL_KIND"]),
                    ("target", "TOOL_TARGET", DEFAULTS["TOOL_TARGET"]),
                    ("provider", "TOOL_PROVIDER", DEFAULTS["TOOL_PROVIDER"]),
                    ("path", "TOOL_PATH", DEFAULTS["TOOL_PATH"]),
                )
            }
            content = (
                "// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause\n"
                "/*\n"
                f" * {name}：由 BCC 工具移植而来，本文件同时包含 BPF 与用户态代码。\n"
                " * Makefile 用 __BPF_TARGET__ 宏分别编译 BPF 对象与用户态程序，\n"
                " * 因此每个工具只需一个源文件，与 BCC 原目录的组织方式一致。\n"
                " */\n"
                "#ifdef __BPF_TARGET__\n"
                + BPF_PART.format(tool=name, **values)
                + "#else\n"
                + USER_PART.format(tool=name, **values)
                + "#endif\n"
            )
        (SRC / f"{name}.c").write_text(content, encoding="utf-8")
    print(f"已生成 {len(names)} 个独立工具源文件")


if __name__ == "__main__":
    main()
