#!/usr/bin/env bash
set -euo pipefail

websix_root="$(cd "$(dirname "$0")/.." && pwd)"
websix_sources="${WEBSIX_CORE_SOURCES:-${websix_root}/build/sources}"
websix_source="${WEBSIX_WEBKIT_SRC:-${websix_sources}/webkitgtk-2.54.3}"
websix_deps="${WEBSIX_CORE_DEPS:-${websix_root}/build/core/deps}"
websix_build="${WEBSIX_CORE_IOS_BUILD:-${websix_root}/build/core/ios}"
websix_jobs="${WEBSIX_CORE_JOBS:-2}"
websix_gems="${WEBSIX_CORE_GEMS:-${websix_root}/build/deps/ruby}"
export WEBSIX_TC="${WEBSIX_TC:?set WEBSIX_TC, see scripts/ios6/env.example.sh}"
export WEBSIX_CORE_CC="$(command -v "${WEBSIX_CORE_CC:-clang}")"
export WEBSIX_CORE_CXX="$(command -v "${WEBSIX_CORE_CXX:-clang++}")"
export WEBSIX_CORE_AR="$(command -v "${WEBSIX_CORE_AR:-llvm-ar}")"
export WEBSIX_CORE_RANLIB="$(command -v "${WEBSIX_CORE_RANLIB:-llvm-ranlib}")"
[[ "${websix_jobs}" =~ ^[1-8]$ ]] || { echo "webkit6: WEBSIX_CORE_JOBS must be between 1 and 8" >&2; exit 1; }
if [[ -d "${websix_gems}" ]]; then
    export GEM_PATH="${websix_gems}${GEM_PATH:+:${GEM_PATH}}"
fi
websix_ruby="$(command -v "${WEBSIX_CORE_RUBY:-ruby}")"
"${websix_ruby}" -rerb -ryaml -rjson -e ''
python3 -B "${websix_root}/scripts/fetch_core.py"
python3 -B "${websix_root}/scripts/fetch_darwin_sources.py"
python3 -B "${websix_root}/scripts/apply_core_patches.py" "${websix_source}" webkit-ios
mkdir -p "${websix_build}"
for WEBSIX_SLICE in armv7 arm64; do
    export WEBSIX_SLICE
    export WEBSIX_SLICE_MIN=7.0
    [[ "${WEBSIX_SLICE}" != armv7 ]] || export WEBSIX_SLICE_MIN=5.0
    export WEBSIX_SLICE_SDK="${websix_deps}/sdk/iPhoneOS-${WEBSIX_SLICE}.sdk"
    export WEBSIX_SLICE_DEPS="${websix_deps}/${WEBSIX_SLICE}"
    websix_runtime="${WEBSIX_SLICE_DEPS}/runtime"
    websix_icu="${WEBSIX_SLICE_DEPS}/icu"
    for websix_file in "${websix_runtime}/lib/libc++.a" "${websix_runtime}/lib/libc++abi.a" \
        "${websix_icu}/lib/libicui18n.a" "${websix_icu}/lib/libicuuc.a" "${websix_icu}/lib/libicudata.a"; do
        [[ -f "${websix_file}" ]] || { echo "webkit6: missing ${websix_file}, run scripts/build_core_deps.sh" >&2; exit 1; }
    done
    websix_flags="-nostdinc++ -isystem \"${websix_runtime}/include/c++/v1\" -nostdlib++ -faligned-allocation -DWEBSIX_DARWIN=1 -I\"${websix_root}/core/darwin\""
    cmake -S "${websix_source}" -B "${websix_build}/${WEBSIX_SLICE}" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="${websix_root}/core/IOSToolchain.cmake" \
        -DCMAKE_CXX_FLAGS="-B \"${WEBSIX_TC}\" -mlinker-version=253 ${websix_flags}" \
        -DCMAKE_CXX_STANDARD_LIBRARIES="\"${websix_runtime}/lib/libc++.a\" \"${websix_runtime}/lib/libc++abi.a\"" \
        -DCMAKE_CXX_FLAGS_RELEASE="${WEBSIX_CORE_CXXFLAGS_RELEASE:--O2 -DNDEBUG}" \
        -DCMAKE_PROJECT_INCLUDE="${websix_root}/core/Probe.cmake" \
        -DWEBSIX_DARWIN_ROOT="${websix_root}/core/darwin" -DWEBSIX_ICU_ROOT="${websix_icu}" \
        -DRuby_EXECUTABLE="${websix_ruby}" -DPORT=JSCOnly -DCMAKE_BUILD_TYPE=Release \
        -DENABLE_STATIC_JSC=ON -DENABLE_C_LOOP=ON -DENABLE_JIT=OFF \
        -DENABLE_WEBASSEMBLY=OFF -DENABLE_SAMPLING_PROFILER=OFF \
        -DENABLE_REMOTE_INSPECTOR=OFF -DENABLE_JSC_GLIB_API=OFF \
        -DUSE_SYSTEM_MALLOC=ON -DEVENT_LOOP_TYPE=Generic -DUSE_HEADER_MAPS=OFF \
        -DENABLE_UNIFIED_BUILDS=ON -DWEBKIT_MAX_BUNDLE_SIZE=8 -DENABLE_API_TESTS=OFF
    cmake --build "${websix_build}/${WEBSIX_SLICE}" --target websix-js websix-js-lifecycle --parallel "${websix_jobs}"
done
for websix_probe in websix-js websix-js-lifecycle; do
    "${WEBSIX_LIPO:-${WEBSIX_TC}/lipo}" -create "${websix_build}/armv7/bin/${websix_probe}" \
        "${websix_build}/arm64/bin/${websix_probe}" -output "${websix_build}/${websix_probe}"
    "${WEBSIX_LIPO:-${WEBSIX_TC}/lipo}" -info "${websix_build}/${websix_probe}"
    "${WEBSIX_LIPO:-${WEBSIX_TC}/lipo}" "${websix_build}/${websix_probe}" -verify_arch armv7 arm64
    python3 -B "${websix_root}/scripts/verify_core_ios.py" "${WEBSIX_OTOOL:-${WEBSIX_TC}/otool}" \
        "${websix_build}/${websix_probe}" "${WEBSIX_NM:-${WEBSIX_TC}/nm}"
done

for websix_library in JavaScriptCore WTF bmalloc; do
    websix_output="${websix_build}/lib${websix_library}.a"
    "${WEBSIX_LIPO:-${WEBSIX_TC}/lipo}" -create "${websix_build}/armv7/lib/lib${websix_library}.a" \
        "${websix_build}/arm64/lib/lib${websix_library}.a" -output "${websix_output}"
    "${WEBSIX_LIPO:-${WEBSIX_TC}/lipo}" "${websix_output}" -verify_arch armv7 arm64
    chmod 644 "${websix_output}"
    "${WEBSIX_LIPO:-${WEBSIX_TC}/lipo}" -info "${websix_output}"
done
