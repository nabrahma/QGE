#!/bin/sh
# usage: build_and_run.sh <msdfgen checkout> <stb checkout>
set -e; M=$1; S=$2; O=$(mktemp -d)
g++ -std=c++17 -O2 -w -DMSDFGEN_PUBLIC= -I"$M" -I"$S" "$(dirname "$0")/coverage_test.cpp" "$M"/core/*.cpp -o "$O/cov"
"$O/cov" /usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf
