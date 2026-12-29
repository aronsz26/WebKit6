#!/usr/bin/env bash
set -euo pipefail

websix_root="$(cd "$(dirname "$0")/.." && pwd)"
websix_tc="${WEBSIX_TC:?set WEBSIX_TC, see scripts/ios6/env.example.sh}"
websix_deps="${WEBSIX_CORE_DEPS:-${websix_root}/build/core/deps}"
websix_core="${WEBSIX_CORE_IOS_BUILD:-${websix_root}/build/core/ios}"
websix_build="${WEBSIX_MEMORY_IOS_BUILD:-${websix_root}/build/core/memory-ios}"
websix_source="${WEBSIX_WEBKIT_SRC:-${WEBSIX_CORE_SOURCES:-${websix_root}/build/sources}/webkitgtk-2.54.3}"
websix_cc="${WEBSIX_CORE_CC:-clang}"
websix_cxx="${WEBSIX_CORE_CXX:-clang++}"
websix_lipo="${WEBSIX_LIPO:-${websix_tc}/lipo}"
websix_otool="${WEBSIX_OTOOL:-${websix_tc}/otool}"
python3 -B "${websix_root}/scripts/apply_core_patches.py" "${websix_source}" webkit-ios
python3 -B "${websix_root}/scripts/apply_core_patches.py" "${websix_source}" webkit-websix
python3 -B "${websix_root}/scripts/apply_core_patches.py" "${websix_source}" webkit-websix-dns
python3 -B "${websix_root}/scripts/apply_core_patches.py" "${websix_source}" webkit-websix-gcm
mkdir -p "${websix_build}"
for websix_arch in armv7 arm64; do
    websix_slice="${websix_build}/${websix_arch}"
    websix_sdk="${websix_deps}/sdk/iPhoneOS-${websix_arch}.sdk"
    websix_runtime="${websix_deps}/${websix_arch}/runtime"
    websix_icu="${websix_deps}/${websix_arch}/icu"
    websix_core_slice="${websix_core}/${websix_arch}"
    for websix_input in "${websix_sdk}/usr/include/mach/mach.h" "${websix_core_slice}/cmakeconfig.h" \
        "${websix_core_slice}/lib/libWTF.a" "${websix_runtime}/lib/libc++.a"; do
        [[ -f "${websix_input}" ]] || { echo "webkit6: missing ${websix_input}, build core-fat first" >&2; exit 1; }
    done
    mkdir -p "${websix_slice}"
    websix_min=7.0
    [[ "${websix_arch}" != armv7 ]] || websix_min=5.0
    websix_flags=(-target "${websix_arch}-apple-ios${websix_min}" -B "${websix_tc}" -mlinker-version=253
        -isysroot "${websix_sdk}" -O2 -Wall -Wextra -Werror -I"${websix_root}/core/darwin")
    "${websix_cc}" "${websix_flags[@]}" -std=c99 -c "${websix_root}/core/darwin/websix_memory.c" -o "${websix_slice}/websix_memory.o"
    "${websix_cc}" "${websix_flags[@]}" -std=c99 -UNDEBUG "${websix_root}/tests/test_memory_darwin.c" \
        "${websix_slice}/websix_memory.o" -o "${websix_slice}/websix-mach-memory"
    websix_cxx_flags=("${websix_flags[@]}" -std=c++23 -DNDEBUG -DHAVE_CONFIG_H=1 -DBUILDING_WEBSIX__=1 -DBUILDING_WITH_CMAKE=1
        -DSTATICALLY_LINKED_WITH_WTF -DSTATICALLY_LINKED_WITH_bmalloc -DSTATICALLY_LINKED_WITH_JavaScriptCore
        -DWEBSIX_DARWIN=1 -DPAS_BMALLOC=1 -D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_EXTENSIVE
        -DU_STATIC_IMPLEMENTATION -fno-strict-aliasing -fno-exceptions -fno-rtti -fvisibility=hidden -fvisibility-inlines-hidden
        -nostdinc++ -isystem "${websix_runtime}/include/c++/v1" -nostdlib++ -faligned-allocation
        -I"${websix_source}/Source/WebCore" -I"${websix_source}/Source/WebCore/PAL" -I"${websix_source}/Source/WTF"
        -I"${websix_core_slice}" -I"${websix_core_slice}/WTF/Headers"
        -I"${websix_core_slice}/bmalloc/Headers" -I"${websix_core_slice}/JavaScriptCore/Headers"
        -I"${websix_core_slice}/JavaScriptCore/PrivateHeaders" -I"${websix_icu}/include"
        -I"${websix_source}/Source/WebCore" -I"${websix_source}/Source/WebCore/platform")
    websix_objects=("${websix_slice}/websix_memory.o")
    websix_inputs=("${websix_root}/core/darwin/MachSendRightWebSix.cpp"
        "${websix_root}/core/webcore/SharedMemoryDarwin.cpp"
        "${websix_source}/Source/WebCore/platform/SharedMemory.cpp"
        "${websix_source}/Source/WebCore/platform/SharedBuffer.cpp"
        "${websix_root}/tests/test_webcore_memory_darwin.cpp")
    for websix_index in "${!websix_inputs[@]}"; do
        websix_object="${websix_slice}/memory-${websix_index}.o"
        "${websix_cxx}" "${websix_cxx_flags[@]}" -c "${websix_inputs[websix_index]}" -o "${websix_object}"
        websix_objects+=("${websix_object}")
    done
    websix_frameworks=(-framework CoreFoundation)
    if [[ "${websix_arch}" == arm64 ]]; then
        websix_frameworks+=(-framework Foundation -lobjc)
    fi
    "${websix_cxx}" "${websix_cxx_flags[@]}" "${websix_objects[@]}" -Wl,-dead_strip \
        "${websix_core_slice}/lib/libWTF.a" "${websix_core_slice}/lib/libJavaScriptCore.a" \
        "${websix_core_slice}/lib/libbmalloc.a" "${websix_icu}/lib/libicui18n.a" \
        "${websix_icu}/lib/libicuuc.a" "${websix_icu}/lib/libicudata.a" \
        "${websix_runtime}/lib/libc++.a" "${websix_runtime}/lib/libc++abi.a" \
        "${websix_frameworks[@]}" -o "${websix_slice}/websix-webcore-memory"
done
for websix_probe in websix-mach-memory websix-webcore-memory; do
    "${websix_lipo}" -create "${websix_build}/armv7/${websix_probe}" "${websix_build}/arm64/${websix_probe}" -output "${websix_build}/${websix_probe}"
    "${websix_lipo}" "${websix_build}/${websix_probe}" -verify_arch armv7 arm64
    "${websix_lipo}" -info "${websix_build}/${websix_probe}"
    python3 -B "${websix_root}/scripts/verify_core_ios.py" "${websix_otool}" "${websix_build}/${websix_probe}" "${WEBSIX_NM:-${websix_tc}/nm}"
done
