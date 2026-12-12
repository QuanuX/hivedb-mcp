#!/bin/sh
# Copyright (c) 2026 QuanuX
# SPDX-License-Identifier: AGPL-3.0-only
set -eu
server=${1:?expected hivedb-mcp executable}
here=$(CDPATH= cd "$(dirname "$0")" && pwd -P)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
start() {
  printf '%s\n' '{"jsonrpc":"2.0","id":0,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"test","version":"1"}}}' '{"jsonrpc":"2.0","method":"notifications/initialized"}'
}
call() {
  printf '{"jsonrpc":"2.0","id":%s,"method":"tools/call","params":{"name":"%s","arguments":%s}}\n' "$1" "$2" "$3"
}
check() {
  jq -se "$1" "$tmp/output" >/dev/null || { cat "$tmp/output" >&2; exit 1; }
}
tickroot=ac518b1a9e19de20fb3f4d0c957bb53068b677c4eec594c0f17fcfb14b5c60ca
traderoot=58db1f23156224c233c837ae59cd5eaa9b05c4ef485acc78a56197b2cadbb6bb
{
  start
  call 1 hive_inspect '{}'
  call 2 hive_as_of '{"exchange_ns":"85","known_through":"3"}'
  call 3 hive_as_of '{"exchange_ns":"85","known_through":"4"}'
  call 4 hive_as_of '{"exchange_ns":"100","known_through":"5"}'
  call 5 hive_scan '{"from_ns":"90","until_ns":"130","limit":2}'
  call 6 hive_scan '{"first":"3","known_through":"4"}'
  call 7 hive_receipt '{"request_id":"9"}'
  call 8 hive_receipt '{"request_id":"11"}'
  call 9 hive_record '{"sequence":"1"}'
  call 10 hive_scan '{"from_ns":"20","until_ns":"10"}'
  call 11 hive_receipt '{"request_id":"18446744073709551616"}'
  call 12 hive_as_of '{"exchange_ns":"1","known_through":"6"}'
} | "$server" --capture "$here/demo.hive" --file-id 42 --root "$tickroot" > "$tmp/output"
check 'length==13 and all(.[1:9][]; .result.isError==false) and all(.[9:][]; .result.isError==true) and
  (map(.result.structuredContent) |
   .[1].source.pinned and .[1].count=="5" and .[2].row==null and .[3].row.value=="-5" and
   .[4].row.arrival_seq=="3" and .[5].next_first=="3" and .[5].rows[1].exchange_ns=="90" and
   (.[6].rows|map(.arrival_seq))==["3","4"] and .[7].receipt.last_seq=="3" and .[8].receipt==null)'
trade="$here/fixtures/trade"
{
  start
  call 1 hive_inspect '{}'
  call 2 hive_record '{"sequence":"2","position":"7"}'
  call 3 hive_record '{"sequence":"2","position":"5"}'
  call 4 hive_record '{"sequence":"4"}'
  call 5 hive_receipt '{"request_id":"4"}'
  call 6 hive_record '{"sequence":"5"}'
  call 7 hive_scan '{}'
} | "$server" --capture "$trade" --file-id 42 --root "$traderoot" > "$tmp/output"
check 'length==8 and all(.[1:6][]; .result.isError==false) and all(.[6:][]; .result.isError) and
  (map(.result.structuredContent) | .[1].count=="4" and .[2].field.value=="ask at or below 20.05" and
  .[2].exchange_ns==null and .[3].field.present==false and (.[4]|has("field")|not) and
  .[5].receipt.root==.[1].source.root and .[5].receipt.last_seq=="4")'
box() {
  call "$1" hive_geo_box "{\"latitude_field\":\"8\",\"longitude_field\":\"9\",\"first\":\"$2\",\"limit\":$3,\"west\":$4,\"south\":$5,\"east\":$6,\"north\":$7}"
}
{
  start
  box 1 1 100 170 -20 -170 20
  box 2 1 3 0 0 0 0
  box 3 4 2 180 -90 180 90
  box 4 6 4 -180 -90 180 90
  call 5 hive_record '{"sequence":"9","position":"2"}'
  box 6 1 1 -181 -20 20 90
  box 7 1 101 -90 -20 20 90
  box 8 1 10 0 10 20 -10
  box 9 11 1 0 0 1 1
} | "$server" --capture "$here/fixtures/points" > "$tmp/output"
check 'length==10 and all(.[1:6][]; .result.isError==false) and all(.[6:][]; .result.isError) and
  (map(.result.structuredContent) | (.[1].matches|map(.sequence))==["1","2","4","5","10"] and
   .[1].invalid==3 and .[1].missing==1 and .[1].examined==10 and .[1].next_first==null and
   .[2].matches[0].sequence=="3" and .[2].next_first=="4" and (.[3].matches|length)==2 and
   .[4].matches==[] and .[4].next_first=="10" and .[5].field.present and .[5].field.value=="")'
reject() {
  if "$server" "$@" </dev/null > "$tmp/output" 2> "$tmp/error"; then
    echo 'Unexpectedly allowed invalid capture' >&2; exit 1
  fi
  test ! -s "$tmp/output"
  ! grep -F "$tmp" "$tmp/error"
}
reject --capture relative
reject --capture "$here/demo.hive" --file-id 42
reject --capture "$here/demo.hive" --file-id 43 --root "$tickroot"
reject --capture "$trade" --file-id 42 --root "$tickroot"
reject --capture "$trade/manifest.hive"
ln -s "$here/demo.hive" "$tmp/link"
reject --capture "$tmp/link"
cp "$here/demo.hive" "$tmp/tail"
printf x >> "$tmp/tail"
reject --capture "$tmp/tail"
cp -R "$trade" "$tmp/corrupt"
for f in "$tmp"/corrupt/*.hvr; do printf x >> "$f"; done
{ start; call 1 hive_record '{"sequence":"1"}'; call 2 hive_receipt '{"request_id":"1"}'; } |
  "$server" --capture "$tmp/corrupt" > "$tmp/output"
check 'length==3 and all(.[1:][]; .result.isError==true)'
echo 'Tick, receipt, record, spatial and integrity checks passed'
