#!/usr/bin/env python3
"""Fuzzes one test, then replays and minimizes any inputs that crash it.

Example: fuzz-test.py output/fuzz_c_lexer CLexer.LexFragments --for 30m
With --replay FILE, only replays a saved input, printing its source text and the sanitizer report.
"""
import argparse
import os
import subprocess
import sys
from pathlib import Path


def run_fuzzer(binary, test, duration, repro_dir):
    """Runs the fuzzer and returns its exit code. Prints a stats line only when edge coverage grows."""
    env = {**os.environ, "FUZZTEST_REPRODUCERS_OUT_DIR": str(repro_dir)}
    cmd = [binary, f"--fuzz={test}", f"--fuzz_for={duration}"]
    proc = subprocess.Popen(cmd, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    last_edges = None
    for line in proc.stdout:
        if line.startswith("[*] Corpus size"):
            edges = line.split("Edges covered:")[1].split("|")[0].strip()
            if edges == last_edges:
                continue
            last_edges = edges
        print(line, end="", flush=True)
    return proc.wait()


def replay(binary, test, reproducer):
    """Runs one saved input through the test, so the sanitizer report and the source text appear again."""
    env = {**os.environ, "FUZZTEST_REPLAY": str(reproducer), "FUZZ_PRINT_INPUT": "1"}
    subprocess.run([binary, f"--gtest_filter={test}"], env=env)


def minimize(binary, test, reproducer, out_dir):
    """Shrinks a saved input for one minute. The result lands in out_dir."""
    out_dir.mkdir(parents=True, exist_ok=True)
    env = {
        **os.environ,
        "FUZZTEST_MINIMIZE_REPRODUCER": str(reproducer),
        "FUZZTEST_REPRODUCERS_OUT_DIR": str(out_dir),
    }
    subprocess.run([binary, f"--fuzz={test}", "--fuzz_for=1m"], env=env)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary", help="fuzz executable")
    parser.add_argument("test", help="Suite.Test name")
    parser.add_argument("--for", dest="duration", default="10m", help="fuzzing time (default: 10m)")
    parser.add_argument("--replay", type=Path, help="replay this reproducer instead of fuzzing")
    parser.add_argument("--out", default="repro", type=Path, help="directory for reproducers (default: repro)")
    args = parser.parse_args()

    if args.replay:
        replay(args.binary, args.test, args.replay)
        return 0

    args.out.mkdir(parents=True, exist_ok=True)
    before = set(args.out.iterdir())

    print(f"== Fuzzing {args.test} for {args.duration}")
    code = run_fuzzer(args.binary, args.test, args.duration, args.out)
    found = sorted(p for p in set(args.out.iterdir()) - before if p.is_file())
    if not found:
        print(f"\n== No reproducers saved (exit code {code}).")
        return code

    for path in found:
        print(f"\n== Replaying {path}")
        replay(args.binary, args.test, path)
        print(f"\n== Minimizing {path}")
        minimize(args.binary, args.test, path, args.out / "min" / path.name)

    print("\n== Reproducers:")
    for path in found:
        print(f"  {path}")
    print(f"Minimized inputs are under {args.out / 'min'}.")
    return 1


if __name__ == "__main__":
    sys.exit(main())
