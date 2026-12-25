#!/usr/bin/env python3
"""Run the same reproducible UI matrix locally and in Actions."""
import concurrent.futures
import json
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
RESOLUTIONS = (
    (800, 480), (1024, 600), (1280, 720), (1600, 720), (1920, 1080),
    (2400, 1080), (2460, 1080), (2560, 1440), (3200, 1440), (1920, 1200),
)
SEEDS = (1, 42, 20261225)
FRAMES = 20000


def run(case):
    name, command = case
    env = {**os.environ, "UBSAN_OPTIONS": "halt_on_error=1:print_stacktrace=1"}
    try:
        result = subprocess.run(command, cwd=ROOT, env=env, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=180)
        output, code = result.stdout, result.returncode
    except subprocess.TimeoutExpired as error:
        output = (error.stdout or b"").decode(errors="replace") + "\nTIMEOUT\n"
        code = 124
    (ROOT / "build/test-results" / f"{name}.log").write_text(output)
    print(f"{'PASS' if code == 0 else 'FAIL'} {name}: {output.strip().splitlines()[-1:]}", flush=True)
    return {"name": name, "exit_code": code, "command": command}


def main():
    (ROOT / "build/test-results").mkdir(parents=True, exist_ok=True)
    cases = []
    for width, height in RESOLUTIONS:
        cases.append((f"scripted-{width}x{height}",
                      ["build/tests/test", str(width), str(height), "0"]))
        for seed in SEEDS:
            cases.append((f"fuzz-{width}x{height}-seed{seed}",
                          ["build/tests/fuzz", str(width), str(height), str(seed), str(FRAMES)]))
    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        results = list(pool.map(run, cases))
    summary = {"resolutions": RESOLUTIONS, "seeds": SEEDS, "frames_per_fuzz": FRAMES,
               "passed": sum(r["exit_code"] == 0 for r in results), "total": len(results),
               "results": results}
    (ROOT / "build/test-results/summary.json").write_text(json.dumps(summary, indent=2) + "\n")
    print(f"{summary['passed']}/{summary['total']} passed; {len(RESOLUTIONS) * len(SEEDS) * FRAMES} random frames")
    return int(summary["passed"] != summary["total"])


if __name__ == "__main__":
    sys.exit(main())
