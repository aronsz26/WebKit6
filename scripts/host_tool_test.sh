#!/usr/bin/env bash
# builds one host tool with the host compiler, then runs a python test against it: scripts/host_tool_test.sh TOOL TEST.py
# the tool builds the way the Makefile built them: c99 with every warning an error, no sanitizer for the jit probe
# because it jumps into a page it wrote and the instrumented run faults before the stub
set -euo pipefail

websix_root="$(cd "$(dirname "$0")/.." && pwd)"
websix_cc="${HOST_CC:-cc}"
websix_out="${websix_root}/build/host"
websix_flags=(-std=c99 -Wall -Wextra -Werror -pedantic -O2 -I"${websix_root}/core")
mkdir -p "${websix_out}"
cd "${websix_root}"
case "${1:?tool}" in
    jit-probe)
        "${websix_cc}" "${websix_flags[@]}" tools/websix_jit_probe.c -o "${websix_out}/websix-jit-probe"
        python3 -B "${2:?test}" "${websix_out}/websix-jit-probe"
        ;;
    proxy)
        websix_curl_cflags="$(pkg-config --cflags libcurl)"
        websix_curl_libs="$(pkg-config --libs libcurl)"
        # shellcheck disable=SC2086
        "${websix_cc}" "${websix_flags[@]}" ${websix_curl_cflags} tools/websix_proxy_cli.c core/websix_stream_proxy.c core/websix_playlist.c core/websix_mp4.c core/websix_ts.c core/websix_hls.c ${websix_curl_libs} -lpthread -o "${websix_out}/websix-proxy-cli"
        # shellcheck disable=SC2086
        "${websix_cc}" "${websix_flags[@]}" ${websix_curl_cflags} tests/test_proxy_local.c core/websix_stream_proxy.c core/websix_playlist.c core/websix_mp4.c core/websix_ts.c core/websix_hls.c ${websix_curl_libs} -lpthread -o "${websix_out}/test_proxy_local"
        python3 -B "${2:?test}" "${websix_out}/websix-proxy-cli"
        "${websix_out}/test_proxy_local"
        ;;
    *) echo "webkit6: unknown host tool $1" >&2; exit 1 ;;
esac
