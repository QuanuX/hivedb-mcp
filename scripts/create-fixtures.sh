#!/bin/sh
# Copyright (c) 2026 QuanuX
# SPDX-License-Identifier: AGPL-3.0-only
# Reproduce the synthetic test captures using the standalone HiveDB writer.
set -eu
hive=${1:-hive}
session=${2:-hivedb-trading-session}
dir=${3:?Choose a new fixture directory}
mkdir "$dir"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"$session" "$dir/trade"
"$hive" record-create "$dir/points" 22 1 73
parent=empty
point() {
  receipt=$("$hive" append-wide "$dir/points" 73 "$parent" "$1" "$1" - 9 "$tmp/point.tsv")
  parent=${receipt##*root=}
}
printf '8\t-20\n9\t170\n' > "$tmp/point.tsv"; point 1
printf '8\t20\n9\t-170\n' > "$tmp/point.tsv"; point 2
printf '8\t0\n9\t0\n' > "$tmp/point.tsv"; point 3
printf '8\t2.25\n9\t180\n' > "$tmp/point.tsv"; point 4
printf '8\t2.25\n9\t-180\n' > "$tmp/point.tsv"; point 5
printf '8\tNaN\n9\t3\n' > "$tmp/point.tsv"; point 6
printf '8\t-91\n9\t181\n' > "$tmp/point.tsv"; point 7
printf '8\t10\n' > "$tmp/point.tsv"; point 8
printf '2\t\n8\t10\n9\t2 9\n' > "$tmp/point.tsv"; point 9
printf '8\t-17.7134\n9\t178.065\n' > "$tmp/point.tsv"; point 10
"$hive" record-verify "$dir/points"
