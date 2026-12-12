#!/bin/sh
# Copyright (c) 2026 QuanuX
# SPDX-License-Identifier: AGPL-3.0-only
set -eu
base=$(CDPATH= cd -P "$(dirname "$0")" && pwd -P)
case "$(uname -s):$(uname -m)" in
  Linux:x86_64) target=linux-x86_64 ;;
  Linux:aarch64|Linux:arm64) target=linux-arm64 ;;
  Darwin:arm64) target=darwin-arm64 ;;
  Darwin:x86_64) target=darwin-x86_64 ;;
  *) echo 'HiveDB MCP supports macOS and Linux on x86-64 or ARM64.' >&2; exit 1 ;;
esac
exec "$base/$target/hivedb-mcp" "$@"
