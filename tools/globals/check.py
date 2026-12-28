#!/usr/bin/env python3
"""Lists every changeable variable of the game and the group it belongs to (docs/VARIABLES.md).

  check.py <build folder>            says which variables no line of groups.txt sorts, and which lines fit nothing
  check.py <build folder> --write    also writes the tables into docs/VARIABLES.md

The build must be without optimisation (cmake -DCMAKE_BUILD_TYPE=Debug), else the compiler merges and hides names. macOS and Linux.
"""
import collections, fnmatch, os, re, subprocess, sys

here = os.path.dirname(os.path.abspath(__file__))
OUTSIDE = {"miniaudio", "sdl1", "sdl2", "sdl3", "macos", "linux", "null", "lab", "main"}  # libraries and the layer below the game
IN_BLOCK = set()  # what is marked with SEAT_VAR (macOS only: elsewhere nm does not tell)
GROUPS = ["seat", "session", "machine", "temp", "fixed"]


def variables(build):
    mac = sys.platform == "darwin"
    for top in ("src/DETHRACE", "src/harness"):
        for folder, _, files in os.walk(os.path.join(build, top)):
            for name in files:
                if not name.endswith(".c.o") or "/test" in folder:
                    continue
                unit = name[:-4]
                if unit in OUTSIDE:
                    continue
                out = subprocess.run(["nm", "-m" if mac else "-P", os.path.join(folder, name)], capture_output=True, text=True).stdout
                for line in out.splitlines():
                    if mac:
                        if not re.search(r"\(__DATA,__(data|bss|common|seat)\)|\(common\)", line):
                            continue
                        symbol = line.split()[-1]
                        if not symbol.startswith("_"):
                            continue
                        symbol = symbol[1:]
                    else:
                        parts = line.split()
                        if len(parts) < 2 or parts[1] not in "bBdDC":
                            continue
                        symbol = parts[0]
                    symbol = re.sub(r"\.\d+$", "", symbol)
                    if mac and "(__DATA,__seat)" in line:
                        IN_BLOCK.add((unit, symbol))
                    yield unit, symbol


def main():
    rules, used = [], set()
    for line in open(os.path.join(here, "groups.txt")):
        line = line.split("#")[0].split()
        if line:
            rules += [(line[0], line[1], n) for n in (line[2:] or [""])]
    found = sorted(set(variables(sys.argv[1])))
    if not found:
        sys.exit("no compiled files in " + sys.argv[1])
    table, unsorted = {g: collections.defaultdict(list) for g in GROUPS}, []
    for unit, symbol in found:
        # an exact name wins over a prefix, a prefix over the rest of the file; among equals the first line
        best = None
        for k, (group, file, name) in enumerate(rules):
            if file == unit and (name == "" or fnmatch.fnmatchcase(symbol, name)):
                rank = (0 if name == symbol else 1 if name else 2, k)
                if best is None or rank < best[0]:
                    best = (rank, group)
        if best is None:
            unsorted.append(unit + ": " + symbol)
        else:
            used.add(best[0][1])
            table[best[1]][unit].append(symbol)
    print(len(found), "variables:", ", ".join("%s %d" % (g, sum(map(len, table[g].values()))) for g in GROUPS))
    for k, (group, file, name) in enumerate(rules):
        if k not in used and name:
            print("fits nothing:", group, file, name)
    print("\n".join("not sorted: " + u for u in unsorted))
    if sys.platform == "darwin":
        seat = {(u, s) for u in table["seat"] for s in table["seat"][u]}
        for u, s in sorted(seat - IN_BLOCK):
            unsorted.append(u)
            print("belongs to a seat, but has no SEAT_VAR:", u, s)
        for u, s in sorted(IN_BLOCK - seat):
            unsorted.append(u)
            print("has SEAT_VAR, but is not in the group seat:", u, s)
    if "--write" in sys.argv:
        path = os.path.join(here, "../../docs/VARIABLES.md")
        text = open(path).read()
        for g in GROUPS:
            rows = "| File | Variables |\n|---|---|\n" + "".join(
                "| `%s.c` | %s |\n" % (u, " ".join("`%s`" % s for s in sorted(table[g][u]))) for u in sorted(table[g]))
            text = re.sub(r"(<!-- %s -->\n).*?(<!-- end -->)" % g, lambda m: m[1] + rows + m[2], text, flags=re.S)
        open(path, "w").write(text)
    return 1 if unsorted else 0


sys.exit(main())
