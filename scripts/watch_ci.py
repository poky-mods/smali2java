#!/usr/bin/env python3
"""Watch the latest GitHub Actions CI run for this repo and print its logs."""
import subprocess
import sys
import time


def gh(*args):
    return subprocess.run(
        ["gh", *args], capture_output=True, text=True, check=False
    )


def latest_run():
    r = gh("run", "list", "--limit", "1", "--json", "databaseId,status,conclusion,displayTitle")
    if r.returncode != 0:
        print(r.stderr, file=sys.stderr)
        return None
    import json
    runs = json.loads(r.stdout or "[]")
    return runs[0] if runs else None


def main():
    deadline = time.time() + 600
    seen = set()
    while time.time() < deadline:
        run = latest_run()
        if not run:
            print("No CI runs found", file=sys.stderr)
            return 1
        rid = run["databaseId"]
        status = run["status"]
        print(f"run {rid}: {status} {run.get('conclusion') or ''} - {run.get('displayTitle')}", flush=True)
        if status == "completed":
            log = gh("run", "view", str(rid), "--log-failed")
            if log.stdout.strip():
                print(log.stdout[-12000:])
            else:
                log = gh("run", "view", str(rid), "--log")
                print(log.stdout[-12000:])
            return 0 if run.get("conclusion") == "success" else 1
        if rid not in seen:
            seen.add(rid)
        time.sleep(5)
    print("Timed out waiting for CI", file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main())
