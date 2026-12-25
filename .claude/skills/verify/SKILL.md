---
name: verify
description: Build, test, benchmark and try to break a change to this order book before calling it done.
---

# Verify a change

Run each block from the repository root as one bash script, so `set -e` stops it at the first failure. The blocks assume Linux or macOS with a Makefile or Ninja generator. Skip a step only if the change cannot affect it, and say which you skipped.

## 1. Try to break it

Do this first, so everything after it runs on the final code.

- Plant the bug your new test is meant to catch, confirm that the test fails, then undo it and check `git diff`.
- For matching or cancel changes, try: one order across several levels, a cancel after a partial fill, a cancel of an unknown, filled or already cancelled id, reuse of a filled id, a market order on an empty book, and quantities near 2^64.
- Known gap: submitting an id that is still resting can trade before it is rejected.

## 2. Build and test

```bash
set -eo pipefail
rm -rf build/new
cmake -S . -B build/new -DCMAKE_BUILD_TYPE=Release
cmake --build build/new --parallel 4 2>&1 | tee build/new.log
if grep 'warning:' build/new.log; then echo 'FIX THE WARNINGS'; exit 1; fi
ctest --test-dir build/new --output-on-failure
python3 -m unittest discover -s viz/tests
./build/new/tests/unit_tests | tail -3    # the README table quotes these counts
```

## 3. Check for memory errors and data races

The study runs the engine, simulator and strategies on several threads, so any change under `src/` or `include/` needs both.

```bash
set -eo pipefail
for san in address,undefined thread; do
  cmake -S . -B "build/$san" -DCMAKE_BUILD_TYPE=Debug -DLOB_BUILD_BENCHMARKS=OFF \
    -DCMAKE_CXX_FLAGS="-fsanitize=$san -fno-sanitize-recover=all"
  cmake --build "build/$san" --parallel 4
  "./build/$san/tests/unit_tests"
done
```

## 4. Build the baseline

Steps 5 and 6 need this. It is the commit your branch started from, built with the same defaults as step 2.

```bash
set -eo pipefail
git fetch origin main
git worktree remove --force build/base-src 2>/dev/null || true
git worktree prune
rm -rf build/base-src build/base
git worktree add --detach build/base-src "$(git merge-base HEAD origin/main)"
cmake -S build/base-src -B build/base -DCMAKE_BUILD_TYPE=Release
cmake --build build/base --parallel 4
```

## 5. Compare output with the baseline

Unless the change is meant to alter results, backtest and study output must match byte for byte. If it is meant to, explain every difference.

```bash
set -eo pipefail
for side in base new; do
  bin="$PWD/build/$side/examples"; out="$PWD/build/out-$side"
  rm -rf "$out"; mkdir -p "$out"; cd "$out"
  "$bin/lob_backtest" > backtest.txt
  "$bin/lob_param_study" > study.txt
  for f in backtest.txt study.txt study_results.json study_results.csv study_runs.csv; do test -s "$f"; done
  cd ../..
done
diff -r build/out-base build/out-new && echo identical
```

## 6. Benchmark

Only for changes to the engine, simulator or study. Let nothing else run on the machine. The runs alternate because shared machines drift by 20% or more, so a single run of each proves nothing.

```bash
set -eo pipefail
cat > build/compare.py <<'EOF'
import os, re, statistics, subprocess, time
sides, runs, times = ("base", "new"), 8, {}
for i in range(runs):
    for side in sides if i % 2 == 0 else sides[::-1]:
        bench = subprocess.run([f"build/{side}/benchmarks/lob_benchmarks"],
                               capture_output=True, text=True, check=True).stdout
        for ns, name in re.findall(r"^\|\s*([\d,.]+) \|.*?`([^`]+)`", bench, re.M):
            times.setdefault(name + ", ns/op", {}).setdefault(side, []).append(float(ns.replace(",", "")))
        start = time.perf_counter()
        subprocess.run([os.path.abspath(f"build/{side}/examples/lob_param_study"), "1"],
                       cwd=f"build/out-{side}", stdout=subprocess.DEVNULL, check=True)
        times.setdefault("study, 1 thread, ms", {}).setdefault(side, []).append((time.perf_counter() - start) * 1e3)
for name, t in times.items():
    cells = [f"{s} {statistics.median(t[s]):8.2f} [{min(t[s]):.2f}-{max(t[s]):.2f}]" for s in sides]
    ratio = statistics.median(n / b for b, n in zip(t["base"], t["new"]))
    print(f"{name:46}", *cells, f"{100 * (ratio - 1):+.1f}%")
EOF
mkdir -p build/out-base build/out-new
python3 build/compare.py
```

Read the study row first: it is the real workload, and a faster microbenchmark can still slow it down. Do not claim a win that is no bigger than the difference you get from comparing the baseline with itself. Never put numbers from another machine in the README.

## 7. Report

Clean up with `git worktree remove --force build/base-src`. Then report what you ran, the numbers with the machine, and anything you did not check.
