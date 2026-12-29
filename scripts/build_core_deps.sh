#!/usr/bin/env bash
set -euo pipefail

websix_root="$(cd "$(dirname "$0")/.." && pwd)"
websix_sources="${WEBSIX_CORE_SOURCES:-${websix_root}/build/sources}"
websix_deps="${WEBSIX_CORE_DEPS:-${websix_root}/build/core/deps}"
websix_jobs="${WEBSIX_CORE_JOBS:-2}"
export WEBSIX_TC="${WEBSIX_TC:?set WEBSIX_TC, see scripts/ios6/env.example.sh}"
export WEBSIX_CORE_CC="$(command -v "${WEBSIX_CORE_CC:-clang}")"
export WEBSIX_CORE_CXX="$(command -v "${WEBSIX_CORE_CXX:-clang++}")"
export WEBSIX_CORE_AR="$(command -v "${WEBSIX_CORE_AR:-llvm-ar}")"
export WEBSIX_CORE_RANLIB="$(command -v "${WEBSIX_CORE_RANLIB:-llvm-ranlib}")"
websix_sdk_v7="${WEBSIX_SDK_V7:?set WEBSIX_SDK_V7}"
websix_sdk_v64="${WEBSIX_SDK_V64:?set WEBSIX_SDK_V64}"
[[ "${websix_jobs}" =~ ^[1-8]$ ]] || { echo "webkit6: WEBSIX_CORE_JOBS must be between 1 and 8" >&2; exit 1; }
[[ -x "${WEBSIX_TC}/ld" ]] || { echo "webkit6: missing Darwin linker at ${WEBSIX_TC}" >&2; exit 1; }
for websix_sdk in "${websix_sdk_v7}"; do
    [[ -f "${websix_sdk}/usr/include/mach/mach.h" ]] || { echo "webkit6: missing Mach headers in ${websix_sdk}" >&2; exit 1; }
done
python3 -B "${websix_root}/scripts/fetch_core_deps.py"
websix_llvm="${WEBSIX_LLVM_SRC:-${websix_sources}/llvm-project-23.1.1}"
websix_icu="${WEBSIX_ICU_SRC:-${websix_sources}/icu-78.3/icu}"
python3 -B "${websix_root}/scripts/apply_core_patches.py" "${websix_llvm}" llvm-ios
mkdir -p "${websix_deps}/host/icu-build" "${websix_deps}/sdk"
websix_deps="$(cd "${websix_deps}" && pwd)"
websix_host_icu="${websix_deps}/host/icu-build"
if [[ ! -f "${websix_host_icu}/Makefile" ]]; then
    (
        cd "${websix_host_icu}"
        "${websix_icu}/source/configure" --prefix="${websix_deps}/host/icu" \
            --disable-shared --enable-static --disable-tests --disable-samples --with-data-packaging=static
    )
fi
make -C "${websix_host_icu}" -j"${websix_jobs}"
make -C "${websix_host_icu}" install

for WEBSIX_SLICE in ${WEBSIX_SLICES:-armv7 arm64}; do
    export WEBSIX_SLICE
    if [[ "${WEBSIX_SLICE}" == armv7 ]]; then
        websix_sdk="${websix_sdk_v7}"
        export WEBSIX_SLICE_MIN=6.0
    else
        websix_sdk="${websix_sdk_v64}"
        export WEBSIX_SLICE_MIN="${WEBSIX_ARM64_MIN:-7.0}"
    fi
    websix_sdk="$(cd "${websix_sdk}" && pwd)"
    export WEBSIX_SLICE_SDK="${websix_deps}/sdk/iPhoneOS-${WEBSIX_SLICE}.sdk"
    if [[ -e "${WEBSIX_SLICE_SDK}" || -L "${WEBSIX_SLICE_SDK}" ]]; then
        [[ "$(readlink -f "${WEBSIX_SLICE_SDK}")" == "${websix_sdk}" ]] || {
            echo "webkit6: SDK changed for ${WEBSIX_SLICE}, use a fresh WEBSIX_CORE_DEPS directory" >&2; exit 1;
        }
    else
        ln -s "${websix_sdk}" "${WEBSIX_SLICE_SDK}"
    fi
    export WEBSIX_SLICE_DEPS="${websix_deps}/${WEBSIX_SLICE}"
    websix_runtime="${WEBSIX_SLICE_DEPS}/runtime"
    websix_runtime_build="${WEBSIX_SLICE_DEPS}/runtime-build"
    cmake -S "${websix_llvm}/runtimes" -B "${websix_runtime_build}" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="${websix_root}/core/IOSToolchain.cmake" \
        -DCMAKE_PROJECT_INCLUDE="${websix_root}/core/Runtime.cmake" \
        -DCMAKE_INSTALL_PREFIX="${websix_runtime}" -DCMAKE_BUILD_TYPE=Release \
        '-DLLVM_ENABLE_RUNTIMES=libcxx;libcxxabi' \
        -DLIBCXX_ENABLE_SHARED=OFF -DLIBCXXABI_ENABLE_SHARED=OFF \
        -DLIBCXXABI_USE_LLVM_UNWINDER=OFF -DLIBCXX_ABI_NAMESPACE=__websix1 \
        -DLIBCXX_HERMETIC_STATIC_LIBRARY=ON -DLIBCXXABI_HERMETIC_STATIC_LIBRARY=ON \
        -DLIBCXX_ENABLE_VENDOR_AVAILABILITY_ANNOTATIONS=OFF \
        -DLIBCXX_INCLUDE_TESTS=OFF -DLIBCXXABI_INCLUDE_TESTS=OFF
    cmake --build "${websix_runtime_build}" --target install-cxx install-cxxabi --parallel "${websix_jobs}"
    mkdir -p "${WEBSIX_SLICE_DEPS}/compiler" "${WEBSIX_SLICE_DEPS}/icu-build"
    cp "${websix_root}/scripts/ios_compiler.py" "${WEBSIX_SLICE_DEPS}/compiler/cc"
    chmod 755 "${WEBSIX_SLICE_DEPS}/compiler/cc"
    ln -sfn cc "${WEBSIX_SLICE_DEPS}/compiler/cxx"
    python3 - "${websix_runtime}" "${WEBSIX_SLICE_DEPS}/compiler/compiler.json" <<'PY'
import json, os, pathlib, sys
runtime = pathlib.Path(sys.argv[1])
configuration = {
    "cc": os.environ["WEBSIX_CORE_CC"], "cxx": os.environ["WEBSIX_CORE_CXX"],
    "flags": ["-target", os.environ["WEBSIX_SLICE"] + "-apple-ios" + os.environ["WEBSIX_SLICE_MIN"],
              "-B", os.environ["WEBSIX_TC"], "-mlinker-version=253", "-isysroot", os.environ["WEBSIX_SLICE_SDK"]],
    "headers": str(runtime / "include/c++/v1"),
    "libraries": [str(runtime / "lib/libc++.a"), str(runtime / "lib/libc++abi.a")]
}
path = pathlib.Path(sys.argv[2])
if path.exists() and json.loads(path.read_text()) != configuration:
    raise SystemExit("webkit6: compiler inputs changed, use a fresh WEBSIX_CORE_DEPS directory")
path.write_text(json.dumps(configuration, indent=2) + "\n")
PY
    websix_icu_build="${WEBSIX_SLICE_DEPS}/icu-build"
    websix_icu_configuration="$(python3 - "${websix_icu}" "${websix_host_icu}" "${WEBSIX_SLICE_DEPS}" <<'PY'
import hashlib, json, pathlib, sys
icu, host, output = map(pathlib.Path, sys.argv[1:])
configuration = {
    "source": str(icu.resolve()), "host_build": str(host.resolve()),
    "configure": hashlib.sha256((icu / "source/configure").read_bytes()).hexdigest(),
    "compiler": json.loads((output / "compiler/compiler.json").read_text()),
    "options": ["static", "static-data", "no-tools", "no-extras", "no-tests", "no-samples"]
}
print(json.dumps(configuration, sort_keys=True))
PY
)"
    if [[ ! -f "${websix_icu_build}/Makefile" || ! -f "${websix_icu_build}/.websix-config.json" || \
        "$(cat "${websix_icu_build}/.websix-config.json")" != "${websix_icu_configuration}" ]]; then
        (
            cd "${websix_icu_build}"
            CC="${WEBSIX_SLICE_DEPS}/compiler/cc" CXX="${WEBSIX_SLICE_DEPS}/compiler/cxx" \
            AR="${WEBSIX_CORE_AR}" RANLIB="${WEBSIX_CORE_RANLIB}" CFLAGS=-O2 CXXFLAGS=-O2 \
                "${websix_icu}/source/configure" --prefix="${WEBSIX_SLICE_DEPS}/icu" \
                --host="${WEBSIX_SLICE}-apple-darwin" --with-cross-build="${websix_host_icu}" \
                --disable-shared --enable-static --disable-tools --disable-extras \
                --disable-tests --disable-samples --with-data-packaging=static
        )
        printf '%s\n' "${websix_icu_configuration}" > "${websix_icu_build}/.websix-config.json"
    fi
    make -C "${websix_icu_build}" -j"${websix_jobs}"
    make -C "${websix_icu_build}" install
done
[[ -n "${WEBSIX_SLICES:-}" ]] || bash "${websix_root}/scripts/build_runtime_ios.sh"
