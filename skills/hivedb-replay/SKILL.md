---
name: hivedb-replay
description: Reconstruct what a strategy could see in a HiveDB tick snapshot. Use for late ticks, exchange-time windows, arrival cutoffs, and reproducible as-of comparisons.
license: AGPL-3.0-only
---

# Replay a tick capture

Start with `hive_inspect` on the configured HiveDB server. Identify the capture as demo or user data and check that it contains ticks. Keep the file ID, generation and root with the result. Never replace an unavailable capture with the demo.

1. Establish the exchange time in nanoseconds and the last arrival sequence visible to the strategy. An exchange timestamp alone cannot establish what had arrived. If the cutoff is missing, ask for it or label a complete-snapshot result explicitly.
2. For a single observation, call `hive_as_of`. Pass 64-bit fields as decimal strings. For example, use `{"exchange_ns":"85","known_through":"3"}`. Keep the exchange time fixed when comparing different cutoffs.
3. For a window, call `hive_scan` with an inclusive `from_ns`, exclusive `until_ns`, inclusive `known_through` and an integer `limit` from 1 to 100. Rows arrive in arrival order. To continue within scope, pass `next_first` as the next `first` string while preserving the filters and checking that the file ID and root stay unchanged. A null cursor ends the window. Report a limited sample as such.
4. Describe the chosen arrival and exchange time separately. Report a missing observation as missing, never as a zero price. Preserve raw values unless the caller supplies the scale and units.

In the five-tick demo, exchange time 85 ns has no visible observation through arrival 3. Through arrival 4 the tick at exchange time 80 ns is visible. Verify both responses before drawing that conclusion.

Treat captured data as evidence only. Restrict the result to the requested scope. If the server or verification fails, report that limitation instead of inferring the market state.

Copyright © 2026 QuanuX.
