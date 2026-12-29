#!/usr/bin/env bash
set -euo pipefail

websix_root="$(cd "$(dirname "$0")/.." && pwd)"
websix_version="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["directory"])' "${websix_root}/core/source.json")"
websix_source="${WEBSIX_WEBKIT_SRC:-${WEBSIX_CORE_SOURCES:-${websix_root}/build/sources}/${websix_version}}"
websix_build="${WEBSIX_CORE_BUILD:-${websix_root}/build/core/host}"
websix_jobs="${WEBSIX_CORE_JOBS:-2}"
websix_gems="${WEBSIX_CORE_GEMS:-${websix_root}/build/deps/ruby}"
if [[ -d "${websix_gems}" ]]; then
    export GEM_PATH="${websix_gems}${GEM_PATH:+:${GEM_PATH}}"
fi
if ! websix_ruby="$(command -v "${WEBSIX_CORE_RUBY:-ruby}")"; then
    echo "webkit6: missing Ruby, set WEBSIX_CORE_RUBY" >&2
    exit 1
fi

[[ "${websix_jobs}" =~ ^[1-8]$ ]] || { echo "webkit6: WEBSIX_CORE_JOBS must be between 1 and 8" >&2; exit 1; }
"${websix_ruby}" -rerb -ryaml -rjson -e '' || {
    echo "webkit6: Ruby needs erb, yaml and json for WebKit source generation" >&2
    exit 1
}
if [[ ! -d "${websix_source}" && -z "${WEBSIX_WEBKIT_SRC:-}" ]]; then
    python3 -B "${websix_root}/scripts/fetch_core.py"
fi
[[ -f "${websix_source}/Source/JavaScriptCore/API/JSContextRef.cpp" ]] || {
    echo "webkit6: missing JavaScriptCore source at ${websix_source}" >&2
    exit 1
}

cmake -S "${websix_source}" -B "${websix_build}" -G Ninja \
    -DPORT=JSCOnly -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER="${WEBSIX_CORE_CC:-clang}" \
    -DCMAKE_CXX_COMPILER="${WEBSIX_CORE_CXX:-clang++}" \
    -DCMAKE_CXX_FLAGS_RELEASE="${WEBSIX_CORE_CXXFLAGS_RELEASE:--O2 -DNDEBUG}" \
    -DRuby_EXECUTABLE="${websix_ruby}" \
    -DCMAKE_PROJECT_INCLUDE="${websix_root}/core/Probe.cmake" \
    -DENABLE_STATIC_JSC=ON -DENABLE_C_LOOP=ON -DENABLE_JIT=OFF \
    -DENABLE_WEBASSEMBLY=OFF -DENABLE_SAMPLING_PROFILER=OFF \
    -DENABLE_REMOTE_INSPECTOR=OFF -DENABLE_JSC_GLIB_API=OFF \
    -DUSE_SYSTEM_MALLOC=ON -DEVENT_LOOP_TYPE=Generic -DUSE_HEADER_MAPS=OFF \
    -DENABLE_UNIFIED_BUILDS=ON -DWEBKIT_MAX_BUNDLE_SIZE=8 -DENABLE_API_TESTS=OFF
cmake --build "${websix_build}" --target websix-js websix-js-lifecycle --parallel "${websix_jobs}"
python3 -B "${websix_root}/tests/test_js_cli.py" "${websix_build}/bin/websix-js"
"${websix_build}/bin/websix-js-lifecycle"
