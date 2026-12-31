#!/usr/bin/env bash
set -euo pipefail

websix_root="$(cd "$(dirname "$0")/.." && pwd)"
websix_mode="${1:-webcore}"
[[ "${websix_mode}" == graphics || "${websix_mode}" == webcore ]] || { echo 'webkit6: expected graphics or webcore' >&2; exit 1; }
websix_deps="${WEBSIX_CORE_DEPS:-${websix_root}/build/core/deps}"
websix_web="${WEBSIX_WEB_DEPS:-${websix_deps}}"
websix_text="${WEBSIX_TEXT_DEPS:-${websix_deps}}"
# cloop is the verified interpreter. llint runs the assembler interpreter from the binary on both slices and
# needs no executable memory, but nothing of it has run on a device yet
websix_interpreter="${WEBSIX_INTERPRETER:-cloop}"
case "${websix_interpreter}" in
    cloop) websix_cloop=ON; websix_default_build="${websix_root}/build/core/webcore-ios" ;;
    llint) websix_cloop=OFF; websix_default_build="${websix_root}/build/core/webcore-ios-llint" ;;
    *) echo 'webkit6: WEBSIX_INTERPRETER must be cloop or llint' >&2; exit 1 ;;
esac
# the armv7 baseline and regexp jit run pages on a real phone (tests/jit_device.sh for the script tests), ios
# 5 is not run. a phone that refuses the executable mapping runs the assembler interpreter of the same binary.
# WEBSIX_ARMV7_JIT=0 builds the c-loop
websix_armv7_jit="${WEBSIX_ARMV7_JIT:-1}"
case "${websix_armv7_jit}" in
    0) ;;
    1) websix_default_build="${websix_root}/build/core/webcore-ios-jit" ;;
    *) echo 'webkit6: WEBSIX_ARMV7_JIT must be 0 or 1' >&2; exit 1 ;;
esac
# webgl runs over the system OpenGL ES (core/webgl), webassembly is the JSC interpreter and jit tiers. a tree
# keeps the value it was configured with, so a switch needs its own WEBSIX_WEBCORE_IOS_BUILD (the webgl trees
# are build/core/webcore-ios-jit-gl)
websix_webgl="${WEBSIX_WEBGL:-ON}"
# the malloc of ios 6 is slow under many small allocations, WEBSIX_MALLOC=mimalloc uses the one webkit ships
websix_malloc_options="-DUSE_SYSTEM_MALLOC=ON"
[[ "${WEBSIX_MALLOC:-system}" != mimalloc ]] || websix_malloc_options="-DUSE_SYSTEM_MALLOC=OFF -DUSE_MIMALLOC=ON -DMI_NO_OPT_ARCH=ON -DMI_EXTRA_CPPDEFS=MI_DEFAULT_ARENA_RESERVE=32768L"
# empty: the slice decides (arm64 uses the webassembly of javascriptcore, which the optimizing compiler needs, armv7 has an engine of its own)
websix_wasm_choice="${WEBSIX_WASM:-}"
[[ "${websix_webgl}" == ON || "${websix_webgl}" == OFF ]] || { echo 'webkit6: WEBSIX_WEBGL must be ON or OFF' >&2; exit 1; }
[[ -z "${websix_wasm_choice}" || "${websix_wasm_choice}" == ON || "${websix_wasm_choice}" == OFF ]] || { echo 'webkit6: WEBSIX_WASM must be ON or OFF' >&2; exit 1; }
websix_build="${WEBSIX_WEBCORE_IOS_BUILD:-${websix_default_build}}"
websix_version="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["directory"])' "${websix_root}/core/source.json")"
websix_source="${WEBSIX_WEBKIT_SRC:-${WEBSIX_CORE_SOURCES:-${websix_root}/build/sources}/${websix_version}}"
websix_llvm="${WEBSIX_LLVM_SRC:-${WEBSIX_CORE_SOURCES:-${websix_root}/build/sources}/llvm-project-23.1.1}"
websix_jobs="${WEBSIX_CORE_JOBS:-2}"
[[ "${websix_jobs}" =~ ^[1-8]$ ]] || { echo 'webkit6: WEBSIX_CORE_JOBS must be between 1 and 8' >&2; exit 1; }
export WEBSIX_TC="${WEBSIX_TC:?set WEBSIX_TC, see scripts/ios6/env.example.sh}"
export WEBSIX_CORE_CC="$(command -v "${WEBSIX_CORE_CC:-clang}")"
export WEBSIX_CORE_CXX="$(command -v "${WEBSIX_CORE_CXX:-clang++}")"
export WEBSIX_CORE_AR="$(command -v "${WEBSIX_CORE_AR:-llvm-ar}")"
export WEBSIX_CORE_RANLIB="$(command -v "${WEBSIX_CORE_RANLIB:-llvm-ranlib}")"
websix_gems="${WEBSIX_CORE_GEMS:-${websix_root}/build/deps/ruby}"
if [[ -d "${websix_gems}" ]]; then
    export GEM_PATH="${websix_gems}${GEM_PATH:+:${GEM_PATH}}"
fi
websix_ruby="$(command -v "${WEBSIX_CORE_RUBY:-ruby}")"
"${websix_ruby}" -rerb -ryaml -rjson -e ''
websix_gperf="${WEBSIX_GPERF:-${WEBSIX_CORE_TOOLS:-${websix_deps}/host/tools}/bin/gperf}"
[[ -x "${websix_gperf}" ]] || { echo 'webkit6: build host gperf with scripts/build_core_tools.py' >&2; exit 1; }
python3 -B "${websix_root}/scripts/fetch_darwin_sources.py"
python3 -B "${websix_root}/scripts/fetch_network_sources.py"
for websix_patch in webkit-ios webkit-websix webkit-websix-media webkit-websix-ios webkit-websix-dns webkit-websix-ios-proxy webkit-websix-gcm webkit-websix-jit webkit-websix-jit-writer webkit-websix-metal webkit-classic webkit-ios10 webkit-ios10-touch webkit-ios10-fonts webkit-ios10-tracking webkit-ios10-worker webkit-ios10-loadlog webkit-ios10-media webkit-ios10-mimalloc webkit-ios10-observers webkit-ios10-observers2 webkit-ios10-retry webkit-ios10-retry2 webkit-ios10-cookies webkit-ios10-cookies2 webkit-ios10-verbindungen webkit-ios10-treffer webkit-ios10-treffer2 webkit-ios10-maus webkit-ios10-leisten webkit-ios10-leisten2 webkit-ios10-bloecke webkit-ios10-zeiger webkit-ios10-zeiger2 webkit-ios10-zeiger3 webkit-ios10-zeiger4 webkit-ios10-zeiger5 webkit-ios10-zeiger6 webkit-ios10-jitplatz webkit-certificate webkit-start webkit-pointer webkit-ios6-decommit webkit-ios6-scroll webkit-ios6-height webkit-ios6-overlap webkit-ios6-scrollers webkit-ios6-skia webkit-ios6-webp webkit-ios6-visible webkit-ios6-jump webkit-ios6-filter webkit-ios6-watchdog webkit-ios6-heap webkit-ios6-pictures webkit-ios6-video webkit-ios6-layout webkit-ios6-jit32 webkit-ios6-certificates webkit-ios6-regexp; do
    # spacing for the San Francisco of ios 10, armv7 has neither that font nor thread_local
    [[ "${websix_patch}" != webkit-ios10-tracking || "${WEBSIX_SLICES:-}" != armv7 ]] || continue
    python3 -B "${websix_root}/scripts/apply_core_patches.py" "${websix_source}" "${websix_patch}"
done
# WEBSIX_SLICES limits the build to one slice, the universal archives need both
websix_slices="${WEBSIX_SLICES:-armv7 arm64}"
[[ "${websix_slices}" == "armv7 arm64" || "${websix_slices}" == armv7 || "${websix_slices}" == arm64 ]] || { echo 'webkit6: WEBSIX_SLICES must be armv7, arm64 or "armv7 arm64"' >&2; exit 1; }
for WEBSIX_SLICE in ${websix_slices}; do
    export WEBSIX_SLICE
    export WEBSIX_SLICE_MIN="${WEBSIX_ARM64_MIN:-7.0}"
    [[ "${WEBSIX_SLICE}" != armv7 ]] || export WEBSIX_SLICE_MIN=6.0
    if [[ "${WEBSIX_SLICE}" == armv7 ]]; then
        export WEBSIX_SLICE_SDK="${WEBSIX_SDK_V7:-${websix_deps}/sdk/iPhoneOS-armv7.sdk}"
    else
        export WEBSIX_SLICE_SDK="${WEBSIX_SDK_V64:-${websix_deps}/sdk/iPhoneOS-arm64.sdk}"
    fi
    export WEBSIX_SLICE_DEPS="${websix_deps}/${WEBSIX_SLICE}"
    websix_runtime="${WEBSIX_SLICE_DEPS}/runtime"
    websix_icu="${WEBSIX_SLICE_DEPS}/icu"
    websix_prefix="${websix_web}/${WEBSIX_SLICE}/web"
    for websix_input in "${websix_runtime}/lib/libc++.a" "${websix_icu}/lib/libicuuc.a" \
        "${websix_text}/${WEBSIX_SLICE}/text/lib/libharfbuzz.a" "${websix_prefix}/websix-inputs.json"; do
        [[ -f "${websix_input}" ]] || { echo "webkit6: missing ${websix_input}, build core, text and web dependencies first" >&2; exit 1; }
    done
    bash "${websix_root}/scripts/check_text_woff2.sh" "${websix_text}/${WEBSIX_SLICE}/text"
    export PKG_CONFIG_PATH=""
    export PKG_CONFIG_LIBDIR="${websix_prefix}/lib/pkgconfig:${websix_icu}/lib/pkgconfig:${websix_text}/${WEBSIX_SLICE}/text/lib/pkgconfig"
    websix_flags="-B \"${WEBSIX_TC}\" -mlinker-version=253 -nostdinc++ -isystem \"${websix_runtime}/include/c++/v1\" -nostdlib++ -faligned-allocation -DWEBSIX_DARWIN=1 -I\"${websix_root}/core/darwin\""
    # both slices compile baseline and DFG, WEBSIX_ARMV7_JIT=0 keeps the armv7 c-loop. FTL is built for arm64 only (it does not exist on
    # 32 bit) and the core allows it at run time on phones with 1.7 GB of memory or more, see websix_memory_limits_for
    websix_js_options="-DENABLE_C_LOOP=${websix_cloop} -DENABLE_JIT=OFF"
    if [[ "${WEBSIX_SLICE}" == armv7 && "${websix_armv7_jit}" == 1 ]]; then
        websix_js_options="-DENABLE_C_LOOP=OFF -DENABLE_JIT=ON -DENABLE_DFG_JIT=ON -DENABLE_FTL_JIT=OFF"
    fi
    # the slowest phone this build is for is the 4S
    [[ "${WEBSIX_SLICE}" != armv7 ]] || websix_flags="${websix_flags} -mcpu=cortex-a9"
    if [[ -n "${websix_wasm_choice}" ]]; then
        websix_wasm="${websix_wasm_choice}"
    elif [[ "${WEBSIX_SLICE}" == arm64 ]]; then
        websix_wasm=ON
    else
        websix_wasm=OFF
    fi
    if [[ "${WEBSIX_SLICE}" == arm64 ]]; then
        websix_js_options="-DENABLE_C_LOOP=OFF -DENABLE_JIT=ON -DENABLE_DFG_JIT=ON -DENABLE_FTL_JIT=ON"
        # the optimizing compiler (B3) is written together with the webassembly jits and does not build without them, and they are on with it
        if [[ "${websix_wasm}" == ON ]]; then
            websix_js_options="${websix_js_options} -DENABLE_WEBASSEMBLY_BBQJIT=ON -DENABLE_WEBASSEMBLY_OMGJIT=ON"
        fi
        websix_flags="${websix_flags} -mcpu=${WEBSIX_ARM64_CPU:-apple-a7}"
    fi
    # a build that counts what pages run, or one that uses the counts (ios10/pgo). armv7 takes the counts of arm64, few functions differ
    websix_flags="${websix_flags} ${WEBSIX_PROFILE_FLAGS:-}"
    # a cmake tree keeps the absolute path it was configured under and cannot be moved: after the project moved, cmake fails or a new tree
    # is built from nothing, so say it here
    websix_cache="${websix_build}/${WEBSIX_SLICE}/CMakeCache.txt"
    if [[ -f "${websix_cache}" ]]; then
        websix_recorded="$(sed -n 's/^CMAKE_CACHEFILE_DIR:INTERNAL=//p' "${websix_cache}")"
        [[ "${websix_recorded}" == "${websix_build}/${WEBSIX_SLICE}" ]] || {
            echo "webkit6: ${websix_cache} was configured for ${websix_recorded}, a cmake tree cannot be moved" >&2
            echo "webkit6: point WEBSIX_WEBCORE_IOS_BUILD at a tree made under this path, or at a new directory (a full build)" >&2
            exit 1
        }
        # the same goes for the sources: a tree made for another WebKit version or source directory is not reused
        websix_home="$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "${websix_cache}")"
        [[ "${websix_home}" == "${websix_source}" ]] || {
            echo "webkit6: ${websix_cache} was configured for the sources in ${websix_home}, not ${websix_source}" >&2
            echo "webkit6: point WEBSIX_WEBCORE_IOS_BUILD at a new directory (a full build) when the WebKit version changes" >&2
            exit 1
        }
    fi
    cmake -S "${websix_source}" -B "${websix_build}/${WEBSIX_SLICE}" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="${websix_root}/core/IOSToolchain.cmake" -DPORT=WebSix -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_CXX_FLAGS="${websix_flags}" \
        -DCMAKE_CXX_STANDARD_LIBRARIES="\"${websix_runtime}/lib/libc++.a\" \"${websix_runtime}/lib/libc++abi.a\" ${WEBSIX_PROFILE_LIBS:-}" \
        -DCMAKE_PROJECT_INCLUDE="${websix_root}/core/WebCoreIOSProbe.cmake" \
        -DWEBSIX_LLVM_SRC="${websix_llvm}" -DWEBSIX_DARWIN_ROOT="${websix_root}/core/darwin" -DWEBSIX_WEBCORE_ROOT="${websix_root}/core/webcore" \
        -DWEBSIX_ICU_ROOT="${websix_icu}" -DRuby_EXECUTABLE="${websix_ruby}" -DGPERF_EXECUTABLE="${websix_gperf}" \
        -DCMAKE_PREFIX_PATH="${websix_prefix};${websix_text}/${WEBSIX_SLICE}/text;${websix_icu}" \
        -DOPENSSL_USE_STATIC_LIBS=ON -DOPENSSL_ROOT_DIR="${websix_prefix}" \
        -DZLIB_LIBRARY_RELEASE="${websix_prefix}/lib/libz.a" -DZLIB_LIBRARY="${websix_prefix}/lib/libz.a" -DZLIB_INCLUDE_DIR="${websix_prefix}/include" \
        -DLIBXML2_LIBRARY="${websix_prefix}/lib/libxml2.a" -DLIBXML2_INCLUDE_DIR="${websix_prefix}/include/libxml2" \
        -DSQLite3_LIBRARY="${websix_prefix}/lib/libsqlite3.a" -DSQLite3_INCLUDE_DIR="${websix_prefix}/include" \
        ${websix_js_options} -DENABLE_VIDEO=ON -DENABLE_MEDIA_SOURCE=ON -DENABLE_OFFSCREEN_CANVAS=ON -DENABLE_WEBGL=${websix_webgl} -DUSE_JPEGXL=${WEBSIX_JXL:-ON} -DENABLE_WEBASSEMBLY=${websix_wasm} -DENABLE_SAMPLING_PROFILER=OFF \
        ${websix_malloc_options} -DUSE_HEADER_MAPS=OFF -DUSE_THIN_ARCHIVES=OFF \
        -DENABLE_UNIFIED_BUILDS=ON -DWEBKIT_MAX_BUNDLE_SIZE=8
    cmake --build "${websix_build}/${WEBSIX_SLICE}" --target websix-skia --parallel "${websix_jobs}"
    if [[ "${websix_mode}" == webcore ]]; then
        cmake --build "${websix_build}/${WEBSIX_SLICE}" --target websix-page websix-js websix-render WebSixCore WebCore JavaScriptCore WTF bmalloc PAL Skia --parallel "${websix_jobs}"
    fi
done
[[ "${websix_slices}" == "armv7 arm64" ]] || exit 0
mkdir -p "${websix_build}/universal"
websix_libraries=(Skia)
websix_probes=(websix-skia)
if [[ "${websix_mode}" == webcore ]]; then
    websix_libraries+=(WebCore JavaScriptCore WTF bmalloc)
    websix_probes+=(websix-page websix-js)
fi
for websix_library in "${websix_libraries[@]}"; do
    websix_output="${websix_build}/universal/lib${websix_library}.a"
    "${WEBSIX_LIPO:-${WEBSIX_TC}/lipo}" -create "${websix_build}/armv7/lib/lib${websix_library}.a" \
        "${websix_build}/arm64/lib/lib${websix_library}.a" -output "${websix_output}"
    "${WEBSIX_LIPO:-${WEBSIX_TC}/lipo}" "${websix_output}" -verify_arch armv7 arm64
    "${WEBSIX_LIPO:-${WEBSIX_TC}/lipo}" -info "${websix_output}"
    chmod 644 "${websix_output}"
done
for websix_probe in "${websix_probes[@]}"; do
    "${WEBSIX_LIPO:-${WEBSIX_TC}/lipo}" -create "${websix_build}/armv7/bin/${websix_probe}" \
        "${websix_build}/arm64/bin/${websix_probe}" -output "${websix_build}/${websix_probe}"
    "${WEBSIX_LIPO:-${WEBSIX_TC}/lipo}" "${websix_build}/${websix_probe}" -verify_arch armv7 arm64
    python3 -B "${websix_root}/scripts/verify_core_ios.py" "${WEBSIX_OTOOL:-${WEBSIX_TC}/otool}" \
        "${websix_build}/${websix_probe}" "${WEBSIX_NM:-${WEBSIX_TC}/nm}"
done
