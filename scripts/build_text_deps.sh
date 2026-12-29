#!/usr/bin/env bash
set -euo pipefail

websix_root="$(cd "$(dirname "$0")/.." && pwd)"
websix_mode="${1:?usage: build_text_deps.sh host|ios}"
[[ "${websix_mode}" == host || "${websix_mode}" == ios ]] || { echo "webkit6: expected host or ios" >&2; exit 1; }
websix_deps="${WEBSIX_CORE_DEPS:-${websix_root}/build/core/deps}"
websix_text_deps="${WEBSIX_TEXT_DEPS:-${websix_deps}}"
websix_web_deps="${WEBSIX_WEB_DEPS:-${websix_deps}}"
websix_build="${WEBSIX_TEXT_BUILD:-${websix_root}/build/core/text}"
websix_sources="${WEBSIX_CORE_SOURCES:-${websix_root}/build/sources}"
websix_jobs="${WEBSIX_CORE_JOBS:-2}"
[[ "${websix_jobs}" =~ ^[1-8]$ ]] || { echo "webkit6: WEBSIX_CORE_JOBS must be between 1 and 8" >&2; exit 1; }
export WEBSIX_CORE_CC="$(command -v "${WEBSIX_CORE_CC:-clang}")"
export WEBSIX_CORE_CXX="$(command -v "${WEBSIX_CORE_CXX:-clang++}")"
export WEBSIX_CORE_AR="$(command -v "${WEBSIX_CORE_AR:-llvm-ar}")"
export WEBSIX_CORE_RANLIB="$(command -v "${WEBSIX_CORE_RANLIB:-llvm-ranlib}")"
python3 -B "${websix_root}/scripts/fetch_text_deps.py"
websix_freetype="${WEBSIX_FREETYPE_SRC:-${websix_sources}/$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["freetype"]["directory"])' "${websix_root}/core/text-deps.json")}"
websix_harfbuzz="${WEBSIX_HARFBUZZ_SRC:-${websix_sources}/$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["harfbuzz"]["directory"])' "${websix_root}/core/text-deps.json")}"
websix_slices=(host)
if [[ "${websix_mode}" == ios ]]; then
    export WEBSIX_TC="${WEBSIX_TC:?set WEBSIX_TC, see scripts/ios6/env.example.sh}"
    websix_slices=(${WEBSIX_SLICES:-armv7 arm64})
fi

for WEBSIX_SLICE in "${websix_slices[@]}"; do
    export WEBSIX_SLICE
    export WEBSIX_SLICE_DEPS="${websix_deps}/${WEBSIX_SLICE}"
    websix_runtime="${WEBSIX_SLICE_DEPS}/runtime"
    websix_icu="${WEBSIX_SLICE_DEPS}/icu"
    websix_c_flags=""
    for websix_file in "${websix_runtime}/lib/libc++.a" "${websix_runtime}/lib/libc++abi.a" \
        "${websix_icu}/lib/libicuuc.a" "${websix_icu}/lib/libicudata.a"; do
        [[ -f "${websix_file}" ]] || { echo "webkit6: missing ${websix_file}, build the core runtime first" >&2; exit 1; }
    done
    websix_flags="-nostdinc++ -isystem \"${websix_runtime}/include/c++/v1\" -nostdlib++ -faligned-allocation"
    websix_libraries="\"${websix_runtime}/lib/libc++.a\" \"${websix_runtime}/lib/libc++abi.a\""
    websix_configuration=()
    if [[ "${WEBSIX_SLICE}" == host ]]; then
        # host ICU was built with the host's C++ library
        websix_libraries+=" -lstdc++ -ldl -pthread"
    else
        export WEBSIX_SLICE_MIN="${WEBSIX_ARM64_MIN:-7.0}"
        [[ "${WEBSIX_SLICE}" != armv7 ]] || export WEBSIX_SLICE_MIN=6.0
        export WEBSIX_SLICE_SDK="${websix_deps}/sdk/iPhoneOS-${WEBSIX_SLICE}.sdk"
        [[ -f "${WEBSIX_SLICE_SDK}/usr/include/mach/mach.h" ]] || { echo "webkit6: missing ${WEBSIX_SLICE} SDK" >&2; exit 1; }
        websix_c_flags="-B \"${WEBSIX_TC}\" -mlinker-version=253"
        websix_flags="${websix_c_flags} ${websix_flags}"
        websix_configuration+=(-DCMAKE_TOOLCHAIN_FILE="${websix_root}/core/IOSToolchain.cmake")
    fi
    cmake -S "${websix_root}/core/text" -B "${websix_build}/${WEBSIX_SLICE}" -G Ninja \
        "${websix_configuration[@]}" -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER="${WEBSIX_CORE_CC}" -DCMAKE_CXX_COMPILER="${WEBSIX_CORE_CXX}" \
        -DCMAKE_C_FLAGS="${websix_c_flags} ${WEBSIX_TEXT_CFLAGS:-}" \
        -DCMAKE_CXX_FLAGS="${websix_flags} ${WEBSIX_TEXT_CXXFLAGS:-}" \
        -DCMAKE_CXX_STANDARD_LIBRARIES="${websix_libraries}" \
        -DCMAKE_TRY_COMPILE_PLATFORM_VARIABLES=CMAKE_CXX_STANDARD_LIBRARIES \
        -DCMAKE_EXE_LINKER_FLAGS="${WEBSIX_TEXT_LDFLAGS:-}" \
        -DCMAKE_AR="${WEBSIX_CORE_AR}" -DCMAKE_RANLIB="${WEBSIX_CORE_RANLIB}" \
        -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_INSTALL_PREFIX="${websix_text_deps}/${WEBSIX_SLICE}/text" \
        -DWEBSIX_FREETYPE_SRC="${websix_freetype}" -DWEBSIX_HARFBUZZ_SRC="${websix_harfbuzz}" \
        -DWEBSIX_ICU_ROOT="${websix_icu}" -DWEBSIX_WEB_ROOT="${websix_web_deps}/${WEBSIX_SLICE}/web"
    cmake --build "${websix_build}/${WEBSIX_SLICE}" --parallel "${websix_jobs}"
    cmake --install "${websix_build}/${WEBSIX_SLICE}"
done

if [[ "${websix_mode}" == host ]]; then
    python3 -B "${websix_root}/tests/test_text_probe.py" "${websix_text_deps}/host/text/bin/websix-text" \
        "${WEBSIX_TEST_FONT:-${websix_harfbuzz}/test/subset/data/fonts/Roboto-Regular.ttf}" \
        "${WEBSIX_TEST_ARABIC_FONT:-${websix_harfbuzz}/test/subset/data/fonts/Amiri-Regular.ttf}"
elif [[ -z "${WEBSIX_SLICES:-}" ]]; then
    mkdir -p "${websix_build}/universal"
    for websix_library in libfreetype.a libharfbuzz.a libharfbuzz-icu.a; do
        "${WEBSIX_LIPO:-${WEBSIX_TC}/lipo}" -create "${websix_text_deps}/armv7/text/lib/${websix_library}" \
            "${websix_text_deps}/arm64/text/lib/${websix_library}" -output "${websix_build}/universal/${websix_library}"
        chmod 644 "${websix_build}/universal/${websix_library}"
        "${WEBSIX_LIPO:-${WEBSIX_TC}/lipo}" "${websix_build}/universal/${websix_library}" -verify_arch armv7 arm64
    done
    "${WEBSIX_LIPO:-${WEBSIX_TC}/lipo}" -create "${websix_text_deps}/armv7/text/bin/websix-text" \
        "${websix_text_deps}/arm64/text/bin/websix-text" -output "${websix_build}/websix-text"
    "${WEBSIX_LIPO:-${WEBSIX_TC}/lipo}" "${websix_build}/websix-text" -verify_arch armv7 arm64
    python3 -B "${websix_root}/scripts/verify_core_ios.py" "${WEBSIX_OTOOL:-${WEBSIX_TC}/otool}" \
        "${websix_build}/websix-text" "${WEBSIX_NM:-${WEBSIX_TC}/nm}"
fi
