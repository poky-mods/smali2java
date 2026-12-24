#!/usr/bin/env python3
"""Lightweight GitHub Actions CI watcher for smali2java.

Uses the authenticated `gh` CLI, streams failure log lines without buffering
entire logs in memory, and needs no third-party packages.

Examples:
    python3 scripts/watch_ci.py                 # watch latest run until done
    python3 scripts/watch_ci.py --once          # show latest status + failures
    python3 scripts/watch_ci.py --full          # include all job log lines
"""

import argparse
import json
import os
import shutil
import subprocess
import sys
import time


def gh_json(args, repo=None, retries=3):
    cmd = ["gh"] + args
    if repo:
        cmd += ["--repo", repo]
    for attempt in range(retries):
        try:
            out = subprocess.check_output(cmd, text=True, stderr=subprocess.DEVNULL, timeout=20)
            return json.loads(out)
        except (subprocess.CalledProcessError, ValueError):
            if attempt == retries - 1:
                raise
            time.sleep(2 * (attempt + 1))
    return []


def latest_run(repo=None):
    runs = gh_json(
        ["run", "list", "--limit", "1", "--json",
         "databaseId,status,conclusion,displayTitle,headSha,workflowName,url,createdAt"],
        repo,
    )
    return runs[0] if runs else None


def stream_logs(run_id, failed_only=True, repo=None, max_lines=200):
    cmd = ["gh", "run", "view", str(run_id)]
    cmd.append("--log-failed" if failed_only else "--log")
    if repo:
        cmd += ["--repo", repo]
    proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    shown = 0
    keywords = ("error:", "fatal error", "undefined reference", "FAILED",
                "Assertion", "Segmentation", "Aborted", "CMake Error",
                "make: ***", "Traceback", "exit status")
    try:
        assert proc.stdout is not None
        for line in proc.stdout:
            if failed_only and not any(k in line for k in keywords):
                continue
            sys.stdout.write(line.rstrip()[:400] + "\n")
            shown += 1
            if shown >= max_lines:
                sys.stdout.write(f"... truncated at {max_lines} lines\n")
                break
    finally:
        if proc.stdout:
            proc.stdout.close()
        err = proc.stderr.read() if proc.stderr else ""
        proc.wait()
    if err.strip():
        sys.stderr.write(err.strip()[:1000] + "\n")


def fetch_report(run_id, repo=None, dest="/tmp/s2j-ci-report"):
    shutil.rmtree(dest, ignore_errors=True)
    cmd = ["gh", "run", "download", str(run_id), "-n", "changes-report", "-D", dest]
    if repo:
        cmd += ["--repo", repo]
    try:
        subprocess.check_call(cmd, stdout=subprocess.DEVNULL, timeout=30)
    except subprocess.CalledProcessError:
        print("No changes-report artifact for this run.", flush=True)
        return
    md = os.path.join(dest, "changes-report.md")
    if os.path.isfile(md):
        with open(md, "r", encoding="utf-8", errors="replace") as f:
            print("--- changes report ---", flush=True)
            for i, line in enumerate(f):
                if i >= 40:
                    print("... (full report in " + md + ")")
                    break
                sys.stdout.write(line)
            sys.stdout.flush()


def tail_progress(run_id, repo=None, limit=8):
    cmd = ["timeout", "12", "gh", "run", "view", str(run_id), "--log"]
    if repo:
        cmd += ["--repo", repo]
    try:
        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    except OSError:
        return
    lines = []
    try:
        assert proc.stdout is not None
        for line in proc.stdout:
            if any(k in line for k in ("[decompile]", "[unhandled]", "[parse]", "s2j: ")):
                lines.append(line.rstrip()[:300])
                if len(lines) > limit:
                    lines.pop(0)
    except subprocess.TimeoutExpired:
        pass
    finally:
        if proc.stdout:
            proc.stdout.close()
        proc.wait(timeout=15)
    for line in lines:
        print("  " + line.split("\t", 1)[-1], flush=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", default=None, help="owner/name (default: current git repo)")
    ap.add_argument("--interval", type=float, default=10.0, help="poll interval in seconds")
    ap.add_argument("--timeout", type=float, default=900.0, help="max seconds to watch")
    ap.add_argument("--once", action="store_true", help="do not wait for completion")
    ap.add_argument("--full", action="store_true", help="show all log lines, not just errors")
    ap.add_argument("--report", action="store_true", help="download and show changes-report artifact")
    ap.add_argument("--tail", action="store_true", help="show latest corpus progress while running")
    ap.add_argument("--max-lines", type=int, default=200)
    args = ap.parse_args()

    start = time.monotonic()
    while True:
        run = latest_run(args.repo)
        if not run:
            print("No workflow runs found.", file=sys.stderr)
            return 1
        rid = run["databaseId"]
        status = run["status"]
        conclusion = run.get("conclusion") or "-"
        print(f"[{rid}] {run['workflowName']} | {status} | {conclusion} | {run['displayTitle']}", flush=True)
        if status == "completed" or args.once:
            if status == "completed" and conclusion != "success":
                print("--- failure log highlights ---", flush=True)
                stream_logs(rid, failed_only=not args.full, repo=args.repo, max_lines=args.max_lines)
            elif args.full:
                stream_logs(rid, failed_only=False, repo=args.repo, max_lines=args.max_lines)
            if args.report and conclusion == "success":
                fetch_report(rid, repo=args.repo)
            return 0 if conclusion == "success" else 1
        if time.monotonic() - start > args.timeout:
            print("Timed out waiting for CI.", file=sys.stderr)
            return 2
        if args.tail:
            try:
                tail_progress(rid, repo=args.repo)
            except (subprocess.CalledProcessError, subprocess.TimeoutExpired, OSError):
                pass
        time.sleep(args.interval)


if __name__ == "__main__":
    sys.exit(main())
