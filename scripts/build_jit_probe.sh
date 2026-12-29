#!/usr/bin/env bash
set -euo pipefail

websix_root="$(cd "$(dirname "$0")/.." && pwd)"
websix_tc="${WEBSIX_TC:?set WEBSIX_TC, see scripts/ios6/env.example.sh}"
websix_sdk_v7="${WEBSIX_SDK_V7:?set WEBSIX_SDK_V7 to the legacy armv7 sdk}"
websix_sdk_v64="${WEBSIX_SDK_V64:?set WEBSIX_SDK_V64 to the patched arm64 sdk}"
websix_lipo="${WEBSIX_LIPO:-${websix_tc}/lipo}"
websix_otool="${WEBSIX_OTOOL:-${websix_tc}/otool}"
websix_stage="${WEBSIX_JIT_STAGE:-${websix_root}/.build-slices/jit-probe}"
websix_output="${WEBSIX_JIT_OUTPUT:-${websix_root}/build/ios-jit-probe}"

for websix_tool in "${websix_tc}/clang" "${websix_lipo}" "${websix_otool}"; do
    [[ -x "${websix_tool}" ]] || { echo "webkit6: missing tool ${websix_tool}" >&2; exit 1; }
done
for websix_sdk in "${websix_sdk_v7}" "${websix_sdk_v64}"; do
    [[ -d "${websix_sdk}/usr/include" ]] || { echo "webkit6: missing sdk headers in ${websix_sdk}" >&2; exit 1; }
done
if [[ -n "${WEBSIX_CRT_V7:-}" && ! -f "${WEBSIX_CRT_V7}" ]]; then
    echo "webkit6: missing WEBSIX_CRT_V7" >&2
    exit 1
fi

rm -rf "${websix_stage}" "${websix_output}"
mkdir -p "${websix_stage}" "${websix_output}"
for websix_arch in armv7 arm64; do
    websix_dir="${websix_stage}/${websix_arch}"
    mkdir -p "${websix_dir}"
    websix_link_extra=()
    if [[ "${websix_arch}" == armv7 ]]; then
        websix_sdk="${websix_sdk_v7}"
        websix_target=arm-apple-darwin11
        websix_min=5.0
        # the ios 5 entry point comes from crt1.3.1.o, the default crt1.o needs LC_MAIN from ios 6
        if [[ -n "${WEBSIX_CRT_V7:-}" ]]; then
            mkdir -p "${websix_dir}/crt"
            cp "${WEBSIX_CRT_V7}" "${websix_dir}/crt/crt1.3.1.o"
            websix_link_extra+=("-L${websix_dir}/crt")
        fi
    else
        websix_sdk="${websix_sdk_v64}"
        websix_target=arm64-apple-darwin
        websix_min=7.0
    fi
    "${websix_tc}/clang" -target "${websix_target}" -B "${websix_tc}" -arch "${websix_arch}" \
        "-miphoneos-version-min=${websix_min}" -isysroot "${websix_sdk}" -std=c99 -Wall -Wextra -Werror -O2 \
        "${websix_root}/tools/websix_jit_probe.c" "${websix_link_extra[@]}" -o "${websix_dir}/websix-jit-probe"
done
"${websix_lipo}" -create "${websix_stage}/armv7/websix-jit-probe" "${websix_stage}/arm64/websix-jit-probe" -output "${websix_output}/websix-jit-probe"
cp "${websix_root}/tools/websix-jit.entitlements" "${websix_output}/websix-jit.entitlements"
"${websix_lipo}" -info "${websix_output}/websix-jit-probe"
"${websix_lipo}" "${websix_output}/websix-jit-probe" -verify_arch armv7 arm64
python3 -B "${websix_root}/scripts/verify_ios.py" "${websix_otool}" "${websix_output}/websix-jit-probe" --system-only
