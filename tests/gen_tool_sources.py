#!/usr/bin/env python3
"""把单文件工具源码拆成 memleak 风格的 <tool>.c / <tool>.bpf.c 两个文件。

本脚本是一次性迁移工具：读取当前 src/<tool>.c 中 __BPF_TARGET__ 条件编译的
两段代码，分别写出用户态源文件与 BPF 源文件。生成的两个文件与现有
memleak.c / memleak.bpf.c 的组织方式一致，便于按工具名直接定位内核态逻辑。
"""
import re
from pathlib import Path

SRC = Path(__file__).resolve().parent.parent
MANIFEST = SRC / "tools_manifest.md"


def tool_names():
    """从清单读取 101 个工具名。"""
    return [
        m.group(1)
        for line in MANIFEST.read_text(encoding="utf-8").splitlines()
        for m in [re.match(r"^- ([a-z0-9_]+) ", line)]
        if m
    ]


def split_sections(text):
    """从单文件源码中提取 BPF 段与用户态段，去掉条件编译标记。"""
    match = re.search(r"#ifdef __BPF_TARGET__\n(.*?)\n#else\n(.*?)\n#endif",
                      text, re.S)
    if not match:
        raise ValueError("未找到 __BPF_TARGET__ 条件编译段")
    bpf_part = match.group(1).replace(
        '#include "../bcc_tools_common.bpf.h"',
        '#include "bcc_tools_common.bpf.h"')
    user_part = match.group(2)
    return bpf_part, user_part


def main():
    names = tool_names()
    if len(names) != 101:
        raise SystemExit(f"工具数量错误：{len(names)}")
    for name in names:
        source = SRC / f"{name}.c"
        bpf_part, user_part = split_sections(
            source.read_text(encoding="utf-8"))

        bpf_file = SRC / f"{name}.bpf.c"
        bpf_file.write_text(
            "// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause\n"
            f"/*\n * {name} 的 BPF 程序，格式与 memleak.bpf.c 一致。\n"
            " * 包含该工具自己的 map 定义与探针入口，事件输出使用\n"
            " * bcc_tools_common.bpf.h 中的公共辅助函数。\n"
            " */\n"
            + bpf_part.rstrip() + "\n",
            encoding="utf-8")

        source.write_text(
            "// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause\n"
            f"/*\n * {name} 的用户态程序，格式与 memleak.c 一致。\n"
            " * BPF 程序在同名的 .bpf.c 文件中，这里只负责参数解析、加载、\n"
            " * 挂载、阻塞等待与资源释放，核心逻辑复用 bcc_tool_runner.h。\n"
            " */\n"
            + user_part.rstrip() + "\n",
            encoding="utf-8")
    print(f"已拆分 {len(names)} 个工具为 .c + .bpf.c")


if __name__ == "__main__":
    main()
