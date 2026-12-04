#!/usr/bin/env python3
"""为每个移植工具生成 <tool>-readme.md 使用说明。

脚本从 tools_manifest.md 读取工具名，从对应的 <tool>.c 中提取工具描述与
挂载配置，并把原 BCC 目录中的 <tool>_example.txt 节选嵌入文档，使每个工具的
典型负载、演示命令、示例输出与字段说明都能随移植版本一起分发。

文档内容按当前实现如实说明：通用参数、挂载点、事件输出字段与部署方式；
运行时字段精调仍需在 arm64 设备上完成，文档中明确标注差异。
"""
import re
from pathlib import Path

SRC = Path(__file__).resolve().parent.parent
MANIFEST = SRC / "tools_manifest.md"
BCC_TOOLS = Path(r"D:\work\ebpf\bcc-master\tools")
EXAMPLE_LINES = 150

KIND_LABELS = {
    "BCC_ATTACH_KPROBE": "内核函数入口探针（kprobe）",
    "BCC_ATTACH_KRETROBE": "内核函数返回探针（kretprobe）",
    "BCC_ATTACH_TRACEPOINT": "静态 tracepoint",
    "BCC_ATTACH_RAW_TRACEPOINT": "raw tracepoint",
    "BCC_ATTACH_UPROBE": "用户态函数入口探针（uprobe）",
    "BCC_ATTACH_URETROBE": "用户态函数返回探针（uretprobe）",
    "BCC_ATTACH_USDT": "用户态静态标记（USDT）",
}

TEMPLATE = """# {tool} 使用说明

## 用途

{desc}

本工具由 BCC 的同名工具移植而来，用户态实现位于 `{tool}.c`，BPF 程序位于
`{tool}.bpf.c`，构建方式与项目中的 `memleak` 完全一致。

## 构建

在 `src/` 目录下执行：

```
make clean && make ARCH=arm64
```

构建产物：

- `./{tool}`：aarch64 静态链接的可执行文件
- `.output/{tool}.bpf.o`：带 BTF 的 BPF 目标文件，随工具一起部署

构建机需要 aarch64 交叉工具链、clang（BPF target）、bpftool以及静态
`libbpf.a`/`libelf.a`/`libz.a`。

## 用法

```
./{tool} [选项]
```

### 通用选项

- `-p PID`, `--pid PID`：只观测指定 PID；`0` 或省略表示不过滤。
- `-i SEC`, `--interval SEC`：输出或快照间隔秒数，范围 1～3600。
- `-b PATH`, `--btf PATH`：目标内核缺少 BTF 时，指定随工具分发的 BPF 目标文件。
- `-h`, `--help`：打印帮助信息。

### 本工具的挂载点

- 挂载类型：{kind_label}
- 目标：{target}
- tracepoint/USDT provider：{provider}
- 用户态二进制路径：{path}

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

以下内容摘自原 BCC 工具目录的 `{tool}_example.txt`，用于说明该工具解决的问题、
典型负载、演示命令、示例输出以及字段含义。完整原文位于：

```
{bcc_example_path}
```

```text
{bcc_example}
```

### 与原 BCC 版本的差异

- 原文档中的专用选项（例如 `-x`、`-T`、`-t`、`-n`、按正则过滤等）在当前移植版本中尚未全部实现；当前统一提供 `-p`、`-i`、`-b`、`-h` 四个通用选项。
- 原文档输出列与当前通用事件字段尚未一一对应；在 arm64 设备上验证时，需要按上述示例逐项核对并补齐字段含义。
- 原文档中的示例负载用于说明工具用途；当前实现只保证编译、加载和事件骨架可用，不保证示例输出逐行一致。

## 部署与权限

只需拷贝 `./{tool}` 与 `.output/{tool}.bpf.o` 两个文件到目标设备，二者同名配对，
不依赖 Python、BCC 或其他工具的 BPF 对象。内核缺少 BTF 时使用：

```
./{tool} --btf {tool}.bpf.o
```

加载 BPF 程序通常需要 root 权限或 `CAP_BPF`/`CAP_PERFMON` 等 capability。
等待事件使用阻塞式 `perf_buffer__poll` 或定时睡眠，空闲时不会占用处理器；
收到 `SIGINT`/`SIGTERM` 后会卸载探针并正常退出。
"""


def tool_names():
    """从清单读取 101 个工具名。"""
    return [
        m.group(1)
        for line in MANIFEST.read_text(encoding="utf-8").splitlines()
        for m in [re.match(r"^- ([a-z0-9_]+) ", line)]
        if m
    ]


def extract_field(text, field):
    """从工具源码的 specs 数组中提取一个字段的字面量。"""
    m = re.search(r"\.%s\s*=\s*([^,\n]+)" % field, text)
    if not m:
        return "NULL"
    return m.group(1).strip().strip('"')


def read_example(name):
    """读取原 BCC 示例文档的前若干行，作为工具说明的参考材料。"""
    path = BCC_TOOLS / f"{name}_example.txt"
    if not path.exists():
        return str(path), "（原 BCC 目录中没有对应的示例文档）"
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    excerpt = "\n".join(lines[:EXAMPLE_LINES]).rstrip()
    if len(lines) > EXAMPLE_LINES:
        excerpt += "\n[...] 原文更长，完整内容请查看上方路径"
    return str(path), excerpt


def main():
    names = tool_names()
    if len(names) != 101:
        raise SystemExit(f"工具数量错误：{len(names)}")
    for name in names:
        source = (SRC / f"{name}.c").read_text(encoding="utf-8")
        desc_m = re.search(r'\.description\s*=\s*"([^"]+)"', source)
        desc = desc_m.group(1) if desc_m else "libbpf 移植工具"
        kind = extract_field(source, "kind")
        target = extract_field(source, "target")
        provider = extract_field(source, "provider")
        path = extract_field(source, "path")
        example_path, example = read_example(name)

        content = TEMPLATE.format(
            tool=name,
            desc=desc,
            kind_label=KIND_LABELS.get(kind, kind),
            target=target,
            provider=provider if provider != "NULL" else "无",
            path=path if path != "NULL" else "无（内核探针）",
            bcc_example_path=example_path,
            bcc_example=example,
        )
        (SRC / f"{name}-readme.md").write_text(content, encoding="utf-8")
    print(f"已生成 {len(names)} 个工具使用说明")


if __name__ == "__main__":
    main()
