# Connect an agent to HiveDB

The host starts `hivedb-mcp` as a local process. Model Context Protocol (MCP) requests and replies travel over standard input and output. This is local interprocess communication (IPC). No listening port or API key is needed. A harness may send tool results to its model provider. Choose a capture whose contents you can share with that provider.

## 1. Start with the demo

Choose **one registration** per host. The native bundle targets Linux and macOS on x86-64 and ARM64. For direct configuration, use the absolute path to the installed executable or the unpacked bundle's `bin/hivedb-mcp` launcher. Keep the platform subdirectories beside the launcher. Run the process on the same machine as the selected capture. Keep `args` empty for the bundled five-tick demo.

Each snippet adds a single server named `hivedb`. Replace `/absolute/path/to/bin/hivedb-mcp` with the real path. If a config already exists, merge the table or just the `hivedb` entry into it. Keep any existing servers, workspace policies and approvals. If the key is taken, choose another name.

| Host | Configuration example | Where to merge it | Where skills go |
| --- | --- | --- | --- |
| [Codex](https://developers.openai.com/codex/mcp/) | [codex.toml](../clients/codex.toml) | `.codex/config.toml` in a trusted project, or `~/.codex/config.toml` | [`.agents/skills`](https://developers.openai.com/codex/skills/) |
| [Antigravity](https://antigravity.google/docs/mcp/) | [antigravity.json](../clients/antigravity.json) | `.agents/mcp_config.json` in a workspace, or `~/.gemini/config/mcp_config.json` | [`.agents/skills`](https://antigravity.google/docs/skills/) |
| [Cursor](https://cursor.com/docs/context/mcp) | [cursor.json](../clients/cursor.json) | `.cursor/mcp.json` in a project | [`.cursor/skills` or `.agents/skills`](https://cursor.com/docs/context/skills) |
| [Claude Code](https://code.claude.com/docs/en/mcp) | [claude-code.json](../clients/claude-code.json) | `.mcp.json` in a project | [`.claude/skills`](https://code.claude.com/docs/en/skills) |
| [Claude Desktop](https://modelcontextprotocol.io/docs/develop/connect-local-servers) | [claude-desktop.json](../clients/claude-desktop.json) | `claude_desktop_config.json` in the application's configuration directory | [Import each skill separately](https://support.claude.com/en/articles/12512198-how-to-create-custom-skills) |

Claude Desktop users can also open the release's `.mcpb` file with [Desktop Extensions](https://support.claude.com/en/articles/10949351-getting-started-with-local-mcp-servers-on-claude-desktop). Leave **Closed capture or demo** set to `demo` for the first run. You can change it to an absolute capture path later. Use the direct JSON configuration if you need to supply verification pins.

## 2. Install the project skills

The [installer](../scripts/install-skills.sh) takes the **skills directory** as its only argument. Run it from the source or unpacked bundle root. For a CMake installation, start in `share/hivedb-mcp` under the installation prefix. Choose the directory for your host from the table. For example, to share skills between Codex and Antigravity in the same workspace, run the installer once.

```sh
sh scripts/install-skills.sh /absolute/path/to/project/.agents/skills
```

The installer accepts relative paths, leaves MCP configuration alone, and refuses existing HiveDB skill folders and symbolic links in the destination path. Use the physical path to your project. Hosts that discover several skill directories need only one copy per workspace.

For Claude Desktop, package one folder per ZIP from the source or unpacked bundle root. In **Customize → Skills**, import the archives you need and enable the skills.

```sh
out="$(mktemp -d)"
for skill in hivedb-replay hivedb-records hivedb-geospatial; do
  (cd skills && zip -qr "$out/$skill.zip" "$skill")
done
printf '%s\n' "$out"
```

## 3. Check the connection

Reload the host or open a new conversation. Inspect the server's tools in the MCP panel. In Codex, `codex mcp get hivedb` checks registration. Antigravity CLI's `agy mcp list` checks global configuration. Check a workspace server in the active workspace. A successful tool call verifies the connection.

> Use HiveDB Replay. Inspect the demo. At exchange time 85 ns, what did the strategy know through arrivals 3 and 4? Include the observed arrival and raw value.

Expect no observation through arrival 3. Through arrival 4, the tick with exchange time 80 ns and raw value −5 is visible. This checks the [replay skill](../skills/hivedb-replay/SKILL.md) and the synthetic snapshot. If only the skill is visible, check the configured executable, its permissions and the host's MCP approvals.

## 4. Select your own closed capture

Set `args` to a list of separate arguments. A tick capture is a file. A record capture is the complete directory containing its manifest and data objects. Use an absolute path and keep private machine paths out of shared configuration.

```json
["--capture", "/absolute/path/to/closed.hive"]
```

For independent verification append both `--file-id` and `--root` with values from a trusted receipt for this snapshot. Replace the example ID and placeholder with your retained decimal ID and 64 lowercase hexadecimal root. Restart the server and call `hive_inspect` to confirm the expected capture.

```json
["--capture", "/absolute/path/to/session", "--file-id", "42", "--root", "REPLACE_WITH_RETAINED_ROOT"]
```

- **[HiveDB Records](../skills/hivedb-records/SKILL.md)** follows application-defined event links. With the [trading session example](https://github.com/QuanuX/HiveDB/blob/main/examples/trading_session.cpp) selected, ask why event 2 triggered order O1 and check request 4's receipt.
- **[HiveDB Geospatial](../skills/hivedb-geospatial/SKILL.md)** checks a range of wide records for points inside a geographic box. Provide the field positions, bounds, starting sequence and number of records to inspect. The trading session example has no coordinates.

To disconnect, remove only the server entry you added or disable the installed extension. Retire just the three HiveDB skill folders you installed, preserving unrelated skills and configuration.

Copyright © 2026 QuanuX. AGPL-3.0-only.
