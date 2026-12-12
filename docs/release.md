# Release and verification

The [0.1.0 release](https://github.com/QuanuX/hivedb-mcp/releases/tag/v0.1.0) ships the MCPB bundle, its SHA-256 checksum and three separate skill archives. The native executables link the reader only. The bundle includes corresponding source and all four pinned build inputs for offline rebuilding.

## Packaging

1. Use a clean Git checkout. Build and run CTest as in the [README](../README.md) on each target system. For Intel macOS set `-DCMAKE_OSX_DEPLOYMENT_TARGET=13.0`. The Linux builds use Clang 18 on Ubuntu 24.04. See the [native build workflow](https://github.com/QuanuX/hivedb-mcp/blob/main/.github/workflows/native.yml).
2. In each of `darwin-x86_64`, `darwin-arm64`, `linux-x86_64` and `linux-arm64` under the native staging directory, place the tested executable and run `shasum -a 256 hivedb-mcp > SHA256SUMS`.
3. Run `sh scripts/package.sh /absolute/native /absolute/build/inputs /absolute/new-output`. Verify the manifest with the official MCPB CLI. Test the extracted launcher with `sh tests/protocol.sh /absolute/extracted/bin/hivedb-mcp` and `sh tests/roundtrip.sh /absolute/extracted/bin/hivedb-mcp`.
4. Upload the immutable release. Match the bundle SHA-256 in the checksum file, the public asset and the MCP Registry descriptor. The registry workflow checks the exact download on Linux and macOS before the publisher can use the repository’s GitHub OIDC identity. The four application configurations are independent of registry discovery.

## Rebuild offline from an extracted bundle

From the top of the extracted directory, run the following commands with CMake 3.31+, Ninja, a C compiler, C++26 compiler and jq installed.

```sh
cmake -S source/adapter -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMCP_VENDOR="$PWD/source/inputs"
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

To compare a capture independently, take the file ID and digest from evidence retained at publication. Use those as startup pins. Do not trust a pin supplied by the capture itself.

Copyright © 2026 QuanuX. AGPL-3.0-only.
