#!/usr/bin/env python3
"""rules.py [--fix]: do our own source files follow our rules? The files that came from dethrace (original-files.txt) are not looked at.

1. No strcpy, strcat, sprintf and the like: they write past the end of a place that is too small. Text_Copy, Text_Add (harness/text.h), snprintf.
2. A comment at the top that says what the file is for.
3. No header included twice.
4. The format of .clang-format, if clang-format 18 is there (pip install clang-format==18.1.8). --fix puts it right.
"""
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FORMAT_VERSION = "18."
UNSAFE = re.compile(r"\b(strcpy|strcat|strncpy|strncat|sprintf|vsprintf|gets)\s*\(")


def our_files():
    original = {line for line in (ROOT / "tools/original-files.txt").read_text().splitlines() if not line.startswith("#")}
    found = [p for folder in ("src", "test") for p in (ROOT / folder).rglob("*.[ch]")]
    return sorted(p for p in found if p.relative_to(ROOT).as_posix() not in original)


def without_comments(text):
    """Comments and strings become blanks, the lines stay where they are."""
    pattern = r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\''
    return re.sub(pattern, lambda m: re.sub(r"[^\n]", " ", m[0]), text, flags=re.S)


def look(path):
    text = path.read_text(encoding="latin-1")
    for number, line in enumerate(without_comments(text).splitlines(), 1):
        if m := UNSAFE.search(line):
            yield number, f"{m[1]} can write past the end: use Text_Copy, Text_Add or snprintf"
    # a header may have its guard first
    top = re.sub(r"\A\s*(#pragma once|#ifndef \w+\s*\n#define \w+)[^\n]*\n", "", text).lstrip()
    if not top.startswith(("//", "/*")):
        yield 1, "say at the top in one to three sentences what this file is for"
    seen = set()
    for number, line in enumerate(text.splitlines(), 1):
        if re.match(r"\s*#\s*(if|else|elif|endif)", line):
            seen = set()  # the other branch may need the same header
        if m := re.match(r'\s*#\s*include\s+([<"][^>"]+[>"])', line):
            if m[1] in seen:
                yield number, f"{m[1]} is included twice"
            seen.add(m[1])


def main():
    fix = "--fix" in sys.argv[1:]
    files = our_files()
    problems = [f"{p.relative_to(ROOT)}:{number}: {what}" for p in files for number, what in look(p)]

    tool = shutil.which("clang-format")
    version = subprocess.run([tool, "--version"], capture_output=True, text=True).stdout if tool else ""
    if f"version {FORMAT_VERSION}" not in version:
        print(f"the format was not checked: no clang-format {FORMAT_VERSION}x here")
        if "--format" in sys.argv[1:]:  # GitHub must check it
            problems.append("clang-format is missing")
    elif fix:
        subprocess.run([tool, "-i", *files], check=True)
    else:
        done = subprocess.run([tool, "--dry-run", *files], capture_output=True, text=True)
        wrong = sorted({line.split(":")[0] for line in done.stderr.splitlines() if "[-Wclang-format-violations]" in line})
        problems += [f"{Path(p).relative_to(ROOT)}: format; tools/rules.py --fix puts it right" for p in wrong]

    print("\n".join(problems) if problems else f"ok: {len(files)} files")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
