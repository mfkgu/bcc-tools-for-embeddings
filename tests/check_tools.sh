#!/bin/sh
# 校验本变更范围内 101 个工具的构建产物是否齐全。
#
# 从 tools_manifest.md 读取工具名，逐个检查当前目录下是否存在同名可执行
# 文件，以及 .output 下是否存在同名 BPF 目标文件。脚本只做只读检查，
# 不修改任何文件；输出汇总的 OK/MISSING 数量，便于全量构建后快速确认。
ok=0
missing=0

for tool in $(sed -n 's/^- \([a-z0-9_]*\) .*/\1/p' tools_manifest.md); do
    if [ -x "$tool" ] && [ -f ".output/$tool.bpf.o" ]; then
        ok=$((ok + 1))
    else
        echo "MISSING $tool"
        missing=$((missing + 1))
    fi
done

echo "OK=$ok MISSING=$missing"
[ "$missing" -eq 0 ]
