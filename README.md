[![HiveDB by QuanuX](https://raw.githubusercontent.com/QuanuX/HiveDB/main/.github/assets/hivedb.webp)](https://quanux.org/HiveDB)

# HiveDB MCP server and agent skills

**[Download the native bundle](https://github.com/QuanuX/hivedb-mcp/releases/tag/v0.1.0) · [Connect your agent](docs/clients.md) · [Geospatial guide](docs/geospatial.md) · [HiveDB engine](https://github.com/QuanuX/HiveDB)**

Ask what a trading strategy knew at a particular instant, why it submitted an order, or which observations fell within a geographic area. This native C++26 server gives Codex, Antigravity, Cursor and Claude six read-only tools. The agent host launches a process and exchanges Model Context Protocol (MCP) messages through standard input and output. This local interprocess communication (IPC) requires no listening port, account or separate database daemon.

## What kind of database is HiveDB?

[HiveDB](https://quanux.org/HiveDB) is an embedded, append-oriented time-series and event database. It keeps two views of time. Exchange time tells you when a market event happened. Arrival order tells you whether that event had reached the strategy. A late quote can change the reconstructed market without changing what a trader knew when an order went out.

The tick format stores ordered observations and integer values. The record format stores original FIX messages and sparse vectors of application-defined fields. Record a quote ID on a decision, a decision ID on an order and an order ID on a fill. Those references form an event graph that an agent can follow through the fields your application defines. Receipts bind committed requests to a file, generation, sequence range and digest.

HiveDB can also hold **spatiotemporal event data**. A record can describe a port observation, vessel location or regional weather reading, with a timestamp, coordinates and measured values. The MCP server can filter those points by geographic bounds, including a region crossing the international date line. It checks at most 100 records per call. The engine has no native spatial index, coordinate transformation or polygon query planner. [Explore the coordinate model, sample data and coverage limits](docs/geospatial.md).

## Start in demo mode

Download `hivedb-mcp-0.1.0.mcpb` and `SHA256SUMS` from the [release](https://github.com/QuanuX/hivedb-mcp/releases/tag/v0.1.0) into a fresh directory. Compare the bundle digest with the published checksum. MCPB clients can open the bundle directly. To use a command-based client, extract it with executable permissions preserved.

```sh
shasum -a 256 -c SHA256SUMS
unzip -q hivedb-mcp-0.1.0.mcpb -d hivedb-mcp
./hivedb-mcp/bin/hivedb-mcp --version
```

Register the absolute path of `bin/hivedb-mcp` with no arguments. The server opens an embedded five-tick [synthetic example](https://github.com/QuanuX/HiveDB/blob/main/examples/replay.sh) and waits for MCP requests. Try this prompt after connecting.

> At exchange time 85 ns, compare the visible market through arrival 3 with the market through arrival 4. Show the file ID, generation and supporting tick.

Through arrival 3, no observation qualifies. At arrival 4, a late tick with exchange time 80 ns and raw value −5 becomes visible. Both answers refer to file 42, generation 2.

### Connect a client

| Client | Server configuration | Project skills |
|---|---|---|
| Codex | [TOML](clients/codex.toml) | `.agents/skills` |
| Antigravity | [MCP settings](clients/antigravity.json) | `.agents/skills` |
| Cursor | [MCP settings](clients/cursor.json) | `.cursor/skills` or `.agents/skills` |
| Claude Code | [Project settings](clients/claude-code.json) | `.claude/skills` |
| Claude Desktop | [Desktop settings](clients/claude-desktop.json) or MCPB | Import the three skill ZIPs separately |

The [client guide](docs/clients.md) covers setup and verification. From the extracted bundle or repository root, run `sh scripts/install-skills.sh /absolute/project/.agents/skills` with the destination for your host. The installer refuses existing HiveDB skill folders. It leaves client settings untouched.

### Read a closed capture

Set the client's launch arguments to `["--capture", "/absolute/path/to/capture"]`. Select a closed tick file or a complete record directory containing its manifest and objects. For an independent identity check, append **both** `--file-id` and `--root` with the retained ID and 64 lowercase hexadecimal digits from a trusted receipt. The server rejects a mismatch, a degraded snapshot or an unpublished tail. A valid internal digest alone cannot prove who supplied the capture.

Each process selects one snapshot at startup. Restart it to select another. Tick rows are verified and held in memory. A record directory opens against a verified manifest and verifies referenced batches when accessed. A successful inspection does not check untouched batches. Keep the selected directory and its parents stable and trusted for the session.

| Skill | Tools | What an agent can do |
|---|---|---|
| [Replay](skills/hivedb-replay/SKILL.md) | `hive_inspect`, `hive_as_of`, `hive_scan` | Inspect identity and replay an exchange-time window through an inclusive arrival cutoff |
| [Records](skills/hivedb-records/SKILL.md) | `hive_record`, `hive_receipt` | Inspect one event, select a sparse field or check a request receipt |
| [Geospatial](skills/hivedb-geospatial/SKILL.md) | `hive_geo_box` | Select timestamped points by latitude and longitude within a bounded sequence range |

Send 64-bit integers as decimal strings to preserve nanoseconds and identifiers. Scans return up to 100 rows in arrival order. The optional exchange interval includes the start and excludes the end. Continue with `next_first`. The point tool limits records examined, including nonmatches. An absent receipt means this snapshot cannot confirm the request.

## Data boundaries

- No tool takes a path, executes shell commands, submits orders or writes to the database. The server links the reader-only HiveDB build. The host controls the startup path. Anyone with tool access can page through its results.
- The default tick or manifest limits are 64 MiB, one million rows and 4,096 generations. The record reader allows up to 320 MiB per referenced batch. One call can touch multiple batches.
- A single requested wide-field value is returned as UTF-8 or hexadecimal up to 4,096 bytes. Larger values return their length and an omission flag. Raw FIX bodies are excluded.
- Treat all field contents as untrusted data. The server operates locally, but an agent host can transmit tool results to a model provider. Use an authorized, redacted copy when appropriate.

## Build and test

Use CMake 3.31+, Ninja, a C++26 compiler, a C compiler, a POSIX shell and jq. The first configuration fetches four source inputs and checks their SHA-256 digests. For an offline build, pass `-DMCP_VENDOR=/absolute/path/to/source/inputs` using the directory inside the extracted bundle.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cmake --install build --prefix "$HOME/.local"
```

The release contains Linux x86-64 and ARM64 builds tested on Ubuntu 24.04, an Intel Mac build targeting macOS 13+ and an Apple silicon build targeting macOS 15+. Mac binaries are unsigned by a distribution identity. The bundle has no native Windows executable. [Release process](docs/release.md).

Copyright © 2026 QuanuX. Licensed under [AGPL-3.0-only](LICENSE). See [NOTICE](NOTICE) for dependencies. QuanuX [does not accept outside contributions](CONTRIBUTING.md).
