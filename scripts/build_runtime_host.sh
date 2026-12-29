#!/usr/bin/env bash
set -euo pipefail

websix_root="$(cd "$(dirname "$0")/.." && pwd)"
websix_sources="${WEBSIX_CORE_SOURCES:-${websix_root}/build/sources}"
websix_deps="${WEBSIX_CORE_DEPS:-${websix_root}/build/core/deps}"
websix_llvm="${WEBSIX_LLVM_SRC:-${websix_sources}/llvm-project-23.1.1}"
websix_icu="${WEBSIX_ICU_SRC:-${websix_sources}/icu-78.3/icu}"
websix_jobs="${WEBSIX_CORE_JOBS:-2}"
websix_cc="$(command -v "${WEBSIX_CORE_CC:-clang}")"
websix_cxx="$(command -v "${WEBSIX_CORE_CXX:-clang++}")"
[[ "${websix_jobs}" =~ ^[1-8]$ ]] || { echo "webkit6: WEBSIX_CORE_JOBS must be between 1 and 8" >&2; exit 1; }
python3 -B "${websix_root}/scripts/fetch_core_deps.py"
python3 -B "${websix_root}/scripts/apply_core_patches.py" "${websix_llvm}" llvm-ios
mkdir -p "${websix_deps}/host"
websix_deps="$(cd "${websix_deps}" && pwd)"
websix_runtime="${websix_deps}/host/runtime"
websix_build="${websix_deps}/host/runtime-build"
cmake -S "${websix_llvm}/runtimes" -B "${websix_build}" -G Ninja \
    -DCMAKE_C_COMPILER="${websix_cc}" -DCMAKE_CXX_COMPILER="${websix_cxx}" \
    -DCMAKE_PROJECT_INCLUDE="${websix_root}/core/Runtime.cmake" \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="${websix_runtime}" \
    '-DLLVM_ENABLE_RUNTIMES=libcxx;libcxxabi' \
    -DLIBCXX_ENABLE_SHARED=OFF -DLIBCXXABI_ENABLE_SHARED=OFF \
    -DLIBCXXABI_USE_LLVM_UNWINDER=OFF -DLIBCXX_ABI_NAMESPACE=__websix1 \
    -DLIBCXX_HERMETIC_STATIC_LIBRARY=ON -DLIBCXXABI_HERMETIC_STATIC_LIBRARY=ON \
    -DLIBCXX_INCLUDE_TESTS=OFF -DLIBCXXABI_INCLUDE_TESTS=OFF
cmake --build "${websix_build}" --target install-cxx install-cxxabi --parallel "${websix_jobs}"
websix_icu_build="${websix_deps}/host/icu-build"
mkdir -p "${websix_icu_build}"
if [[ ! -f "${websix_icu_build}/Makefile" ]]; then
    (
        cd "${websix_icu_build}"
        "${websix_icu}/source/configure" --prefix="${websix_deps}/host/icu" \
            --disable-shared --enable-static --disable-tests --disable-samples --with-data-packaging=static
    )
fi
make -C "${websix_icu_build}" -j"${websix_jobs}"
make -C "${websix_icu_build}" install
"${websix_cxx}" -std=c++23 -nostdinc++ -isystem "${websix_runtime}/include/c++/v1" -nostdlib++ \
    -DU_STATIC_IMPLEMENTATION -I"${websix_deps}/host/icu/include" -Wall -Wextra -Werror \
    "${websix_root}/tools/websix_runtime_probe.cpp" \
    "${websix_deps}/host/icu/lib/libicui18n.a" "${websix_deps}/host/icu/lib/libicuuc.a" \
    "${websix_deps}/host/icu/lib/libicudata.a" \
    "${websix_runtime}/lib/libc++.a" "${websix_runtime}/lib/libc++abi.a" \
    -lstdc++ -ldl -pthread -o "${websix_deps}/host/websix-runtime-probe"
python3 -B "${websix_root}/tests/test_runtime_probe.py" "${websix_deps}/host/websix-runtime-probe"
