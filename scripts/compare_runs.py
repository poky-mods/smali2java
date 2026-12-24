#!/usr/bin/env python3
"""Compare two smali2java output trees and emit a compact changes report.

Memory-friendly: streams files line by line, caps the unified diff size, and
never holds the whole corpus in memory.
"""

import argparse
import difflib
import json
import os
import sys

MAX_FILE_BYTES = 256 * 1024
MAX_DIFF_LINES = 4000
MAX_PATCH_BYTES = 2 * 1024 * 1024


def list_files(root):
    found = {}
    if not os.path.isdir(root):
        return found
    for base, _dirs, files in os.walk(root):
        for name in files:
            if not name.endswith(".java"):
                continue
            full = os.path.join(base, name)
            rel = os.path.relpath(full, root).replace(os.sep, "/")
            found[rel] = full
    return found


def read_lines(path):
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        return f.readlines()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--old", required=True)
    ap.add_argument("--new", required=True)
    ap.add_argument("--report", required=True, help="output directory")
    ap.add_argument("--old-run", default="")
    ap.add_argument("--new-run", default="")
    ap.add_argument("--old-log", default="")
    ap.add_argument("--new-log", default="")
    args = ap.parse_args()

    os.makedirs(args.report, exist_ok=True)
    old = list_files(args.old)
    new = list_files(args.new)
    keys = sorted(set(old) | set(new))

    added, removed, changed, unchanged, skipped = [], [], [], [], 0
    patch_lines = []
    patch_bytes = 0
    total_added_lines = 0
    total_removed_lines = 0

    for rel in keys:
        if rel not in old:
            added.append(rel)
            continue
        if rel not in new:
            removed.append(rel)
            continue
        o, n = old[rel], new[rel]
        if open(o, "rb").read() == open(n, "rb").read():
            unchanged.append(rel)
            continue
        if os.path.getsize(o) > MAX_FILE_BYTES or os.path.getsize(n) > MAX_FILE_BYTES:
            changed.append((rel, -1, -1, True))
            skipped += 1
            continue
        ol, nl = read_lines(o), read_lines(n)
        diff = list(difflib.unified_diff(ol, nl, fromfile="old/" + rel,
                                         tofile="new/" + rel, n=1))
        plus = sum(1 for l in diff if l.startswith("+") and not l.startswith("+++"))
        minus = sum(1 for l in diff if l.startswith("-") and not l.startswith("---"))
        total_added_lines += plus
        total_removed_lines += minus
        changed.append((rel, plus, minus, False))
        if patch_bytes < MAX_PATCH_BYTES and len(patch_lines) < MAX_DIFF_LINES:
            chunk = diff[:MAX_DIFF_LINES - len(patch_lines)]
            patch_lines.extend(chunk)
            patch_bytes += sum(len(x) for x in chunk)

    def log_summary(path):
        if not path or not os.path.isfile(path):
            return "n/a"
        with open(path, "r", encoding="utf-8", errors="replace") as f:
            for line in f:
                if "files," in line and "methods decompiled" in line:
                    return line.strip()
        return "n/a"

    summary = {
        "old_run": args.old_run,
        "new_run": args.new_run,
        "old_files": len(old),
        "new_files": len(new),
        "unchanged": len(unchanged),
        "changed": len(changed),
        "added": len(added),
        "removed": len(removed),
        "diff_skipped_large": skipped,
        "lines_added": total_added_lines,
        "lines_removed": total_removed_lines,
        "old_summary": log_summary(args.old_log),
        "new_summary": log_summary(args.new_log),
    }

    with open(os.path.join(args.report, "changes-summary.json"), "w") as f:
        json.dump(summary, f, indent=2)
    with open(os.path.join(args.report, "changes.patch"), "w") as f:
        f.writelines(patch_lines)

    lines = [
        "# Smali2Java corpus diff report",
        "",
        f"- Baseline run: `{args.old_run or 'none'}`",
        f"- Current run: `{args.new_run or 'none'}`",
        f"- Java files: {summary['old_files']} -> {summary['new_files']}",
        f"- Unchanged: **{summary['unchanged']}** | Changed: **{summary['changed']}** "
        f"| Added: **{summary['added']}** | Removed: **{summary['removed']}**",
        f"- Diff lines: +{summary['lines_added']} / -{summary['lines_removed']} "
        f"(large files skipped: {skipped})",
        f"- Baseline summary: `{summary['old_summary']}`",
        f"- Current summary: `{summary['new_summary']}`",
        "",
    ]
    if changed:
        lines += ["## Changed files", ""]
        for rel, plus, minus, big in changed[:200]:
            mark = "(large, diff skipped)" if big else f"+{plus}/-{minus}"
            lines.append(f"- `{rel}` {mark}")
        if len(changed) > 200:
            lines.append(f"- ... and {len(changed) - 200} more (see changes.patch)")
    if added:
        lines += ["", "## Added", ""] + [f"- `{r}`" for r in added[:100]]
    if removed:
        lines += ["", "## Removed", ""] + [f"- `{r}`" for r in removed[:100]]
    lines.append("")

    report_path = os.path.join(args.report, "changes-report.md")
    with open(report_path, "w") as f:
        f.write("\n".join(lines))
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a") as f:
            f.write("\n".join(lines[:30]) + "\n")

    print(json.dumps(summary))
    return 0


if __name__ == "__main__":
    sys.exit(main())
