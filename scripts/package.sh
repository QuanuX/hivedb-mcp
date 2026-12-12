#!/bin/sh
# Copyright (c) 2026 QuanuX
# SPDX-License-Identifier: AGPL-3.0-only
set -eu
# Run at the root of a clean checkout. All arguments are absolute.
native=${1:?native build folders}
inputs=${2:?CMake inputs folder}
out=${3:?new output folder}
for dir in "$native" "$inputs" "$out"; do
  case "$dir" in /*) ;; *) exit 2 ;; esac
done
test -z "$(git status --porcelain)"
mkdir "$out"
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage/bin" "$stage/source/adapter" "$stage/source/inputs" "$stage/scripts"
git archive --format=tar -o "$stage/source.tar" HEAD CMakeLists.txt CONTRIBUTING.md LICENSE NOTICE README.md clients docs packaging scripts skills src tests
tar -xf "$stage/source.tar" -C "$stage/source/adapter"
cp packaging/manifest.json "$stage/"
cp packaging/launcher.sh "$stage/bin/hivedb-mcp"
cp LICENSE NOTICE README.md "$stage/"
cp -R clients docs skills "$stage/"
cp scripts/install-skills.sh "$stage/scripts/"
for file in HiveDB.tar.gz blake3.tar.gz json.hpp json-license.txt; do
  hash=$(shasum -a 256 "$inputs/$file" | cut -c1-64)
  grep -Fq "$hash" CMakeLists.txt
  cp "$inputs/$file" "$stage/source/inputs/"
done
for platform in darwin-x86_64 darwin-arm64 linux-x86_64 linux-arm64; do
  (cd "$native/$platform" && shasum -a 256 -c SHA256SUMS)
  mkdir "$stage/bin/$platform"
  cp "$native/$platform/hivedb-mcp" "$stage/bin/$platform/"
  chmod 755 "$stage/bin/$platform/hivedb-mcp"
done
chmod 755 "$stage/bin/hivedb-mcp" "$stage/scripts/install-skills.sh"
(
  cd "$stage"
  zip -Xqr "$out/hivedb-mcp-0.1.0.mcpb" manifest.json bin clients docs skills scripts source LICENSE NOTICE README.md
  cd skills
  for skill in hivedb-replay hivedb-records hivedb-geospatial; do
    zip -Xqr "$out/$skill.zip" "$skill"
  done
)
(cd "$out" && shasum -a 256 hivedb-mcp-0.1.0.mcpb > SHA256SUMS && shasum -a 256 *.zip > SKILL-SHA256SUMS)
