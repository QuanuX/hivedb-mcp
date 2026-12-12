#!/bin/sh
# Copyright (c) 2026 QuanuX
# SPDX-License-Identifier: AGPL-3.0-only
# Explicit destination only. Never edit the host's MCP server configuration.
set -euC
umask 077
unset CDPATH

if [ "$#" -ne 1 ] || [ -z "$1" ]; then
    printf 'Usage: %s SKILL_DIRECTORY\n' "$0" >&2
    exit 2
fi

base=$(cd -P "$(dirname "$0")/.." && pwd -P)
case "$1" in
    /*) target=$1 ;;
    *) target=$(pwd -P)/$1 ;;
esac
skills='hivedb-replay hivedb-records hivedb-geospatial'

# Refuse redirected workspace folders before creating any directories.
while [ "$target" != / ] && [ "${target%/}" != "$target" ]; do
    target=${target%/}
done
component=$target
while [ "$component" != / ]; do
    if [ -L "$component" ]; then
        printf 'Use the physical path instead of a symbolic link: %s\n' "$component" >&2
        exit 1
    fi
    component=$(dirname "$component")
done

for skill in $skills; do
    folder=$target/$skill
    if [ -e "$folder" ] || [ -L "$folder" ]; then
        printf 'Existing skill left untouched: %s\n' "$folder" >&2
        exit 1
    fi
    for file in SKILL.md agents/openai.yaml; do
        if [ ! -f "$base/skills/$skill/$file" ]; then
            printf 'Missing source: %s/%s\n' "$skill" "$file" >&2
            exit 1
        fi
    done
done

mkdir -p "$target"
for skill in $skills; do
    folder=$target/$skill
    mkdir "$folder"
    mkdir "$folder/agents"
    cat "$base/skills/$skill/SKILL.md" > "$folder/SKILL.md"
    cat "$base/skills/$skill/agents/openai.yaml" > "$folder/agents/openai.yaml"
    printf 'Installed %s\n' "$folder"
done
