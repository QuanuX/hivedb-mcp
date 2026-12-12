#!/bin/sh
# Copyright (c) 2026 QuanuX
# SPDX-License-Identifier: AGPL-3.0-only
set -eu
server=${1:?Expected path to hivedb-mcp}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

initialize() {
    printf '{"jsonrpc":"2.0","id":"init","method":"initialize","params":{"protocolVersion":"%s","clientInfo":{"name":"test","version":"1"},"capabilities":{}}}\n' "$1"
}
ready='{"jsonrpc":"2.0","method":"notifications/initialized"}'
ping='{"jsonrpc":"2.0","id":0,"method":"ping"}'

# Each invocation is one independent stdio session, including the calls that fail.
# Every physical line must contain exactly one JSON message. Reject stdout noise.
session() {
    "$server" > "$work/out"
    jq -eRs '
      def rpc: .jsonrpc == "2.0" and has("id") and (has("result") != has("error"));
      select(endswith("\n")) | split("\n")[:-1] | map(fromjson) |
      select(all(.[]; if type == "array" then all(.[]; rpc) else rpc end))
    ' "$work/out" > "$work/messages"
}
check() {
    if ! jq -e "$@" "$work/messages" > /dev/null; then
        cat "$work/messages" >&2
        exit 1
    fi
}

for version in 2025-11-25 2025-06-18 2025-03-26 2024-11-05; do
    {
        initialize "$version"
        printf '%s\n' "$ready" "$ping"
        cat <<'RPC'
{"jsonrpc":"2.0","id":1,"method":"tools/list","params":{"_meta":{"progressToken":"one"}}}
{"jsonrpc":"2.0","id":"inspect","method":"tools/call","params":{"name":"hive_inspect"}}
{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"hive_as_of","arguments":{"exchange_ns":"85","known_through":"4"}}}
RPC
    } | session
    check --arg v "$version" '
      map(.id) == ["init",0,1,"inspect",2] and
      .[0].result.protocolVersion == $v and
      .[0].result.serverInfo.name == "hivedb-mcp" and
      .[0].result.capabilities.tools.listChanged == false and .[1].result == {} and
      (.[2].result.tools | length == 6 and all(.[]; .inputSchema.additionalProperties == false)) and
      all(.[3:][].result;
        .isError == false and .content[0].type == "text" and
        (.content[0].text | fromjson | .source | type == "object") and
        (if $v >= "2025-06-18" then .structuredContent == (.content[0].text | fromjson)
         else (has("structuredContent") | not) end)) and
      (.[4].result.content[0].text | fromjson | .row != null)
    '
done

# Early, out-of-order and repeated handshakes cannot unlock or reset a session.
{
    printf '%s\n' "$ready" "$ping"
    cat <<'RPC'
{"jsonrpc":"2.0","id":1,"method":"tools/list"}
{"jsonrpc":"2.0","id":2,"method":"initialize","params":{"protocolVersion":"2025-11-25"}}
RPC
    initialize future
    printf '%s\n' '{"jsonrpc":"2.0","id":3,"method":"tools/list"}' "$ready"
    printf '%s\n' '{"jsonrpc":"2.0","id":4,"method":"initialize"}'
    cat <<'RPC'
{"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":0}}
{"jsonrpc":"2.0","method":"tools/call","params":{"name":"hive_inspect"}}
{"jsonrpc":"2.0","id":5,"method":"not/a/method"}
{"jsonrpc":"2.0","id":6,"method":"tools/list","params":{"cursor":"next"}}
{"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":"unknown"}}
{"jsonrpc":"2.0","id":8,"method":"tools/call","params":{"name":"hive_inspect","arguments":[]}}
{"jsonrpc":"2.0","id":9,"method":"tools/call","params":{"name":"hive_inspect","arguments":{"path":"forbidden-input"}}}
{"jsonrpc":"2.0","id":10,"method":"tools/call","params":{"name":"hive_as_of","arguments":{"known_through":"4"}}}
{"jsonrpc":"2.0","id":11,"method":"tools/call","params":{"name":"hive_as_of","arguments":{"known_through":4,"exchange_ns":"85"}}}
{"jsonrpc":"2.0","id":12,"method":"tools/call","params":{"name":"hive_as_of","arguments":{"known_through":"4","exchange_ns":"bad-number"}}}
{"jsonrpc":"2.0","id":13,"method":"ping"}
RPC
} | session
check '
  map(.id) == [0,1,2,"init",3,4,5,6,7,8,9,10,11,12,13] and
  .[0].result == {} and .[3].result.protocolVersion == "2025-11-25" and
  (map(.error.code // empty) == [-32002,-32602,-32002,-32600,-32601,-32602,-32602,-32602]) and
  all(.[10:14][]; .result.isError == true and .result.content[0].type == "text") and
  (tostring | contains("forbidden-input") | not) and .[-1].result == {}
'

{
    initialize 2025-11-25
    printf '%s\n' "$ready" '{' 'null' '[]' "[$ping]"
    printf '%s\n' '{"jsonrpc":"2.0","id":null,"method":"ping"}'
    printf '%s\n' '{"jsonrpc":"2.0","id":1,"id":2,"method":"ping"}'
    printf '%s\n' '{"jsonrpc":"2.0","id":3,"method":"ping","params":{"a":1,"\u0061":2}}'
    printf '%s\000ignored\n' "$ping"
    printf '%s\377\n' "$ping"
    awk 'BEGIN { for(i=0;i<40;i++) printf "["; for(i=0;i<40;i++) printf "]"; print "" }'
    awk 'BEGIN { for(i=0;i<65537;i++) printf " "; print "" }'
    printf '%s\r\n' "$ping"
} | session
check '
  length == 13 and
  (.[1:-1] | all(.[]; .id == null) and
   map(.error.code) == [-32700,-32600,-32600,-32600,-32600,-32700,-32700,-32700,-32700,-32700,-32700]) and
  .[-1].id == 0 and .[-1].result == {}
'

# Before batching was removed, batches with only notifications produced no reply.
{
    initialize 2025-03-26
    printf '%s\n' "$ready" "[$ready]" "[$ping,$ready]" '[]'
} | session
check 'length == 3 and (.[1] | length == 1 and .[0].id == 0 and .[0].result == {}) and .[2].error.code == -32600'
echo 'HiveDB MCP protocol checks passed'
