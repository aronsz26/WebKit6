#!/usr/bin/env bash
set -euo pipefail

websix_root="$(cd "$(dirname "$0")/.." && pwd)"
websix_deps="${WEBSIX_CORE_DEPS:-${websix_root}/build/core/deps}"
websix_tc="${WEBSIX_TC:?set WEBSIX_TC, see scripts/ios6/env.example.sh}"
websix_lipo="${WEBSIX_LIPO:-${websix_tc}/lipo}"
websix_otool="${WEBSIX_OTOOL:-${websix_tc}/otool}"
mkdir -p "${websix_deps}/universal"

for websix_slice in armv7 arm64; do
    websix_prefix="${websix_deps}/${websix_slice}"
    websix_libraries=("${websix_prefix}/runtime/lib/libc++.a"
        "${websix_prefix}/runtime/lib/libc++abi.a"
        "${websix_prefix}/icu/lib/libicui18n.a"
        "${websix_prefix}/icu/lib/libicuuc.a"
        "${websix_prefix}/icu/lib/libicudata.a")
    websix_link=()
    for websix_library in "${websix_libraries[@]}"; do
        [[ -f "${websix_library}" ]] || { echo "webkit6: missing ${websix_library}, run scripts/build_core_deps.sh" >&2; exit 1; }
        "${websix_lipo}" "${websix_library}" -verify_arch "${websix_slice}"
        # force every object into the probe to expose unused imports of newer ios APIs
        websix_link+=(-Xlinker -force_load -Xlinker "${websix_library}")
    done
    "${websix_prefix}/compiler/cxx" -std=c++23 -O2 -Wall -Wextra -Werror \
        -DU_STATIC_IMPLEMENTATION -I"${websix_prefix}/icu/include" -I"${websix_root}/core/darwin" \
        "${websix_root}/tools/websix_runtime_probe.cpp" "${websix_link[@]}" \
        -o "${websix_prefix}/websix-runtime-probe"
done

"${websix_lipo}" -create "${websix_deps}/armv7/websix-runtime-probe" \
    "${websix_deps}/arm64/websix-runtime-probe" -output "${websix_deps}/websix-runtime-probe"
"${websix_lipo}" "${websix_deps}/websix-runtime-probe" -verify_arch armv7 arm64
"${websix_lipo}" -info "${websix_deps}/websix-runtime-probe"
python3 -B "${websix_root}/scripts/verify_core_ios.py" "${websix_otool}" \
    "${websix_deps}/websix-runtime-probe" "${WEBSIX_NM:-${websix_tc}/nm}"

for websix_library in runtime/lib/libc++.a runtime/lib/libc++abi.a \
    icu/lib/libicui18n.a icu/lib/libicuuc.a icu/lib/libicudata.a; do
    websix_output="${websix_deps}/universal/$(basename "${websix_library}")"
    "${websix_lipo}" -create "${websix_deps}/armv7/${websix_library}" \
        "${websix_deps}/arm64/${websix_library}" -output "${websix_output}"
    "${websix_lipo}" "${websix_output}" -verify_arch armv7 arm64
    chmod 644 "${websix_output}"
    "${websix_lipo}" -info "${websix_output}"
done
