#!/bin/sh
# Runs every prototype that needs only gcc and libc. Linux x86-64. Takes about three minutes on two cores.
# tcc and clang are optional: without them their hot-reload timing rows show an error.
# Set RELACY=<clone of github.com/dvyukov/relacy> to include the model check.
set -e
cd "$(dirname "$0")"; O=$(mktemp -d)
echo "== jobs: functional tests and timings"
gcc -std=c11 -O2 -Wall -Wextra jobs/job_system.c -o "$O/js" -lpthread; "$O/js"
echo "== jobs: ThreadSanitizer"
gcc -std=c11 -O1 -g -fsanitize=thread -DJS_SMALL jobs/job_system.c -o "$O/jst" -lpthread; "$O/jst"
echo "== jobs: planted bug, must fail"
gcc -std=c11 -O1 -g -fsanitize=thread -DJS_SMALL -DJS_BREAK_PUBLISH jobs/job_system.c -o "$O/jsb" -lpthread
if "$O/jsb" >"$O/jsb.log" 2>&1; then echo "FAIL: planted bug was not caught"; exit 1; else echo "ok, caught"; fi
if [ -n "$RELACY" ]; then echo "== jobs: Relacy model check"
  g++ -std=c++20 -O2 -w -I"$RELACY" jobs/deque_relacy_test.cpp -o "$O/rl"; "$O/rl" 2; fi
echo "== lighting: cascades against brute force"
gcc -O3 -march=native -std=gnu11 lighting/rc_ref.c -o "$O/rc" -lm; "$O/rc"
echo "== lighting: shader tile layout against rc_ref"
gcc -O3 -march=native -std=gnu11 -w lighting/rc_layout_check.c -o "$O/rl2" -lm; "$O/rl2"
echo "== lighting: Haar against a BC4-style coder"
gcc -O3 -march=native -std=gnu11 lighting/haar_ref.c -o "$O/haar" -lm; "$O/haar"
echo "== text: batching 10,000 instances"
gcc -O2 -march=x86-64-v2 text/batch_bench.c -o "$O/bb" -lm; "$O/bb"
echo "== hot reload"
if ./hot_reload/run.sh >"$O/hr.log" 2>&1; then grep -E "ALL PASSED|small|11k" "$O/hr.log"; else cat "$O/hr.log"; exit 1; fi
if [ -n "$GPU" ]; then echo "== gpu smoke"; BUILD_DIR="$O/gpu" ./gpu_smoke/run.sh; fi
if [ -n "$SCRIPT" ]; then echo "== lua script host"; BUILD_DIR="$O/script" ./script/run.sh; fi
echo "ALL KIT CHECKS PASSED"
