"""Remove function hints that split a real function.

Reads the rexglue codegen console output; every "unresolved branch/jump from S
to T" means a declared entry point lies between S and T. Those entries (and any
"outranked by import") are deleted from the hints TOML.

Usage: python prune_bad_hints.py <functions.toml> <codegen_console.txt>
"""
import re
import sys

toml_path, log_path = sys.argv[1], sys.argv[2]
log = open(log_path, errors="replace").read()

spans = set()
for m in re.finditer(r"Unresolved conditional branch to 0x([0-9A-F]+) from 0x([0-9A-F]+)", log):
    spans.add((int(m.group(2), 16), int(m.group(1), 16)))
for m in re.finditer(r"Jump target 0x([0-9A-F]+) unresolved at bctr 0x([0-9A-F]+)", log):
    spans.add((int(m.group(2), 16), int(m.group(1), 16)))
for m in re.finditer(r"b[a-z]* 0x([0-9A-F]+) from 0x([0-9A-F]+) - target not in any function", log):
    spans.add((int(m.group(2), 16), int(m.group(1), 16)))
outranked = {int(m.group(1), 16) for m in re.finditer(r"0x([0-9A-F]+) outranked by import", log)}

lines = open(toml_path).read().splitlines()
# Only the auto-discovered section (after the first blank line) may be pruned.
first_blank = lines.index("")
kept, removed = [], []
for i, line in enumerate(lines):
    m = re.match(r"0x([0-9A-Fa-f]+) = \{\}", line)
    if m and i > first_blank:
        a = int(m.group(1), 16)
        bad = a in outranked or any(min(s, t) < a <= max(s, t) for s, t in spans)
        if bad:
            removed.append(a)
            continue
    kept.append(line)
if not removed and spans:
    # No hint sits inside a span, so the culprit is a hint just before it that
    # started a function which ends too early. Drop the nearest preceding hint
    # from the code-materialised section (the least certain ones).
    marker = next(i for i, l in enumerate(kept) if "built in code" in l)
    hints = sorted(int(re.match(r"0x([0-9A-Fa-f]+)", l).group(1), 16)
                   for l in kept[marker:] if l.startswith("0x"))
    for s, t in spans:
        lo = min(s, t)
        before = [h for h in hints if lo - 0x2000 <= h <= lo]
        if before:
            removed.append(before[-1])
    drop = {f"0x{a:08X} = {{}}" for a in removed}
    kept = [l for i, l in enumerate(kept) if not (i > marker and l in drop)]
    removed = sorted(set(removed))
open(toml_path, "w").write("\n".join(kept) + "\n")
print(f"spans={len(spans)} removed={len(removed)}: {' '.join(f'{a:08X}' for a in removed)}")
