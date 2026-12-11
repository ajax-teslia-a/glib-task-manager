#!/usr/bin/env python3
"""Run glib_task_manager with a scripted session and verify key output invariants."""

import re
import subprocess
import sys
from pathlib import Path

EXPECTED_STATS = [
    (0, 0, 0),
    (4, 3, 0),
    (4, 3, 2),
    (3, 2, 1),
]

EXPECTED_TOP_ORDER = [
    "deploy",
    "solo",
    "write",
    "test",
    "write the report",
    "cleanup",
]

EXPECTED_RUN_ORDER = [
    "cleanup",
    "write",
]


def check_subsequence_order(text: str, items: list[str], label: str) -> None:
    pos = 0
    for item in items:
        needle = f'"{item}"'
        idx = text.find(needle, pos)
        if idx == -1:
            raise AssertionError(f"{label}: expected {needle} after offset {pos}")
        pos = idx + len(needle)


def main() -> int:
    if len(sys.argv) < 3:
        print(f"Usage: {sys.argv[0]} <session.txt> <command...>", file=sys.stderr)
        return 2

    session_path = Path(sys.argv[1])
    cmd = sys.argv[2:]

    with session_path.open("rb") as stdin_file:
        proc = subprocess.run(cmd, stdin=stdin_file, capture_output=True, text=True)

    if proc.returncode != 0:
        sys.stderr.write(proc.stderr)
        print(f"Command failed with exit code {proc.returncode}", file=sys.stderr)
        return proc.returncode

    stdout = proc.stdout

    # 1. Verify STATS state progression (also confirms `quit` stopped before trailing `stats`)
    stats = [
        tuple(int(x) for x in m)
        for m in re.findall(r"STATS: tasks \((\d+)\), unique tags \((\d+)\), queued \((\d+)\)", stdout)
    ]
    if stats != EXPECTED_STATS:
        print(f"STATS mismatch:\n  expected: {EXPECTED_STATS}\n  actual:   {stats}", file=sys.stderr)
        return 1

    # 2. Verify relative priority ordering in `top 100` and FIFO/requeue ordering in `run`
    top_blocks = re.findall(r"Top task list:\n((?:   \d+\..*\n)+)", stdout)
    if len(top_blocks) < 2:
        print(f"Expected at least 2 'Top task list:' blocks, got {len(top_blocks)}", file=sys.stderr)
        return 1
    check_subsequence_order(top_blocks[1], EXPECTED_TOP_ORDER, "top 100")

    run_lines = "\n".join(re.findall(r"Run task .*", stdout))
    check_subsequence_order(run_lines, EXPECTED_RUN_ORDER, "run order")

    print(f"Session verified: {len(stats)} STATS checkpoints, top & run order OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
