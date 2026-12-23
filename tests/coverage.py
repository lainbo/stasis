#!/usr/bin/env python3
"""端到端测试没有运行到的界面代码按错误处理，精确到表达式。由 ctest 在 e2e 之后运行。

用法：coverage.py --profiles <profraw 文件>... --libraries <静态库>...
"""

import argparse
import json
import subprocess
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CODE_REGION = 0


def run(*command):
    return subprocess.run(["xcrun", *command], check=True, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL).stdout


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--profiles", nargs="+", required=True)
    parser.add_argument("--libraries", nargs="+", required=True)
    arguments = parser.parse_args()
    libraries = arguments.libraries
    data = str(Path(arguments.profiles[0]).with_name("e2e.profdata"))
    run("llvm-profdata", "merge", "-sparse", *arguments.profiles, "-o", data)
    objects = [argument for library in libraries[1:] for argument in ("-object", library)]
    report = json.loads(run("llvm-cov", "export", libraries[0], *objects, f"-instr-profile={data}"))

    # 头文件里的函数会在多个源文件里各出现一次，任何一处运行过就算。
    counts = Counter()
    for function in report["data"][0]["functions"]:
        for line, column, end_line, end_column, count, file, _, kind in function["regions"]:
            path = Path(function["filenames"][file])
            if kind == CODE_REGION and path.is_relative_to(ROOT / "src"):
                counts[path.relative_to(ROOT), line, column, end_line, end_column] += count
    if not counts:
        sys.exit("覆盖数据里没有 src 的代码，检查 CMakeLists.txt 里的编译选项")

    errors = []
    for (path, line, column, end_line, end_column), count in sorted(counts.items()):
        text = (ROOT / path).read_text().split("\n")[line - 1]
        # Q_OBJECT 展开出的函数由 Qt 调用；Q_UNREACHABLE 本来就不该运行到。
        if count or "Q_OBJECT" in text or "Q_UNREACHABLE" in text:
            continue
        end = end_column - 1 if line == end_line else None
        errors.append(f"{path}:{line}: 没有端到端测试运行到这里：{text.encode()[column - 1 : end].decode().strip()}")
    if errors:
        errors.append("在 tests/e2e.cpp 里像用户那样操作到这些代码，并检查结果。运行不到的代码要删掉。")
    print("\n".join(errors) or "没有发现问题")
    return bool(errors)


if __name__ == "__main__":
    sys.exit(main())
