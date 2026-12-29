#!/usr/bin/env bash
set -euo pipefail

websix_root="$(cd "$(dirname "$0")/.." && pwd)"
websix_mode="${1:-webcore}"
[[ "${websix_mode}" == configure || "${websix_mode}" == webcore || "${websix_mode}" == graphics || "${websix_mode}" == memory || "${websix_mode}" == raster || "${websix_mode}" == fonts || "${websix_mode}" == platform || "${websix_mode}" == page || "${websix_mode}" == page-adapter-sanitize || "${websix_mode}" == core ]] || { echo "webkit6: expected configure, webcore, graphics, memory, raster, fonts, platform, page, page-adapter-sanitize or core" >&2; exit 1; }
if [[ "${websix_mode}" != graphics && "$(uname -s)" != Linux ]]; then
    echo "webkit6: the WebCore host probes currently require Linux" >&2
    exit 1
fi
websix_memory_sanitize="${WEBSIX_MEMORY_SANITIZE:-OFF}"
[[ "${websix_memory_sanitize}" == ON || "${websix_memory_sanitize}" == OFF ]] || { echo "webkit6: WEBSIX_MEMORY_SANITIZE must be ON or OFF" >&2; exit 1; }
websix_version="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["directory"])' "${websix_root}/core/source.json")"
websix_source="${WEBSIX_WEBKIT_SRC:-${WEBSIX_CORE_SOURCES:-${websix_root}/build/sources}/${websix_version}}"
websix_build="${WEBSIX_WEBCORE_BUILD:-${websix_root}/build/core/webcore-host}"
websix_c_flags="${WEBSIX_CORE_CFLAGS_RELEASE:--O2 -DNDEBUG}"
websix_cxx_flags="${WEBSIX_CORE_CXXFLAGS_RELEASE:--O2 -DNDEBUG}"
websix_link_flags="${WEBSIX_CORE_LINK_FLAGS:-}"
if [[ "${websix_memory_sanitize}" == ON ]]; then
    websix_build="${websix_build}-memory-sanitize"
    websix_c_flags="${websix_c_flags} -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined"
    websix_cxx_flags="${websix_cxx_flags} -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined"
    websix_link_flags="${websix_link_flags} -fsanitize=address,undefined"
fi
websix_deps="${WEBSIX_CORE_DEPS:-${websix_root}/build/core/deps}"
websix_tools="${WEBSIX_CORE_TOOLS:-${websix_deps}/host/tools}"
websix_text="${WEBSIX_TEXT_DEPS:-${websix_deps}}/host/text"
websix_icu="${websix_deps}/host/icu"
websix_jobs="${WEBSIX_CORE_JOBS:-2}"
websix_gems="${WEBSIX_CORE_GEMS:-${websix_root}/build/deps/ruby}"
[[ "${websix_jobs}" =~ ^[1-8]$ ]] || { echo "webkit6: WEBSIX_CORE_JOBS must be between 1 and 8" >&2; exit 1; }
if [[ -d "${websix_gems}" ]]; then
    export GEM_PATH="${websix_gems}${GEM_PATH:+:${GEM_PATH}}"
fi
websix_ruby="$(command -v "${WEBSIX_CORE_RUBY:-ruby}")" || { echo "webkit6: missing Ruby, install it or set WEBSIX_CORE_RUBY" >&2; exit 1; }
"${websix_ruby}" -rerb -ryaml -rjson -e '' || { echo "webkit6: Ruby needs erb, yaml and json" >&2; exit 1; }
websix_gperf="${WEBSIX_GPERF:-${websix_tools}/bin/gperf}"
[[ -x "${websix_gperf}" ]] || { echo "webkit6: missing host gperf, run scripts/build_core_tools.py or set WEBSIX_GPERF" >&2; exit 1; }
for websix_file in "${websix_text}/lib/libharfbuzz-icu.a" "${websix_text}/lib/libfreetype.a" "${websix_icu}/lib/libicuuc.a"; do
    [[ -f "${websix_file}" ]] || { echo "webkit6: missing ${websix_file}, run scripts/build_runtime_host.sh and scripts/build_text_deps.sh" >&2; exit 1; }
done
bash "${websix_root}/scripts/check_text_woff2.sh" "${websix_text}"
if [[ ! -d "${websix_source}" && -z "${WEBSIX_WEBKIT_SRC:-}" ]]; then
    python3 -B "${websix_root}/scripts/fetch_core.py"
fi
python3 -B "${websix_root}/scripts/fetch_network_sources.py"
python3 -B "${websix_root}/scripts/apply_core_patches.py" "${websix_source}" webkit-ios
python3 -B "${websix_root}/scripts/apply_core_patches.py" "${websix_source}" webkit-websix
python3 -B "${websix_root}/scripts/apply_core_patches.py" "${websix_source}" webkit-websix-media
python3 -B "${websix_root}/scripts/apply_core_patches.py" "${websix_source}" webkit-websix-dns
python3 -B "${websix_root}/scripts/apply_core_patches.py" "${websix_source}" webkit-websix-gcm

cmake -S "${websix_source}" -B "${websix_build}" -G Ninja \
    -DPORT=WebSix -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER="${WEBSIX_CORE_CC:-clang}" -DCMAKE_CXX_COMPILER="${WEBSIX_CORE_CXX:-clang++}" \
    -DCMAKE_C_FLAGS_RELEASE="${websix_c_flags}" -DCMAKE_CXX_FLAGS_RELEASE="${websix_cxx_flags}" \
    -DCMAKE_EXE_LINKER_FLAGS="${websix_link_flags}" \
    -DCMAKE_PREFIX_PATH="${websix_text};${websix_icu}${WEBSIX_WEBCORE_PREFIX_PATH:+;${WEBSIX_WEBCORE_PREFIX_PATH}}" \
    -DWEBSIX_ICU_ROOT="${websix_icu}" -DGPERF_EXECUTABLE="${websix_gperf}" -DRuby_EXECUTABLE="${websix_ruby}" \
    -DWEBSIX_WEBCORE_ROOT="${WEBSIX_WEBCORE_ROOT:-${websix_root}/core/webcore}" \
    -DCMAKE_PROJECT_INCLUDE="${websix_root}/core/WebCoreProbe.cmake" \
    -DENABLE_C_LOOP=ON -DENABLE_JIT=OFF -DENABLE_VIDEO=ON -DENABLE_MEDIA_SOURCE=ON -DENABLE_OFFSCREEN_CANVAS=ON -DENABLE_WEBASSEMBLY=OFF -DENABLE_SAMPLING_PROFILER=OFF \
    -DUSE_SYSTEM_MALLOC=ON -DUSE_HEADER_MAPS=OFF -DUSE_THIN_ARCHIVES=OFF \
    -DENABLE_UNIFIED_BUILDS=ON -DWEBKIT_MAX_BUNDLE_SIZE=8
if [[ "${websix_mode}" == configure ]]; then
    exit 0
fi
if [[ "${websix_mode}" == graphics || "${websix_mode}" == webcore ]]; then
    cmake --build "${websix_build}" --target websix-skia --parallel "${websix_jobs}"
    websix_harfbuzz="${WEBSIX_HARFBUZZ_SRC:-${WEBSIX_CORE_SOURCES:-${websix_root}/build/sources}/$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["harfbuzz"]["directory"])' "${websix_root}/core/text-deps.json")}"
    python3 -B "${websix_root}/tests/test_skia_probe.py" "${websix_build}/bin/websix-skia" \
        "${WEBSIX_TEST_FONT:-${websix_harfbuzz}/test/subset/data/fonts/Roboto-Regular.ttf}" \
        "${WEBSIX_TEST_ARABIC_FONT:-${websix_harfbuzz}/test/subset/data/fonts/Amiri-Regular.ttf}"
fi
if [[ "${websix_mode}" == memory || "${websix_mode}" == webcore ]]; then
    cmake --build "${websix_build}" --target websix-memory --parallel "${websix_jobs}"
    python3 -B "${websix_root}/tests/test_webcore_memory.py" "${websix_build}/bin/websix-memory"
fi
if [[ "${websix_mode}" == raster || "${websix_mode}" == webcore ]]; then
    cmake --build "${websix_build}" --target websix-raster websix-raster-platform --parallel "${websix_jobs}"
    python3 -B "${websix_root}/tests/test_webcore_raster.py" "${websix_build}/bin/websix-raster"
fi
if [[ "${websix_mode}" == fonts || "${websix_mode}" == webcore ]]; then
    cmake --build "${websix_build}" --target websix-fonts websix-font-platform --parallel "${websix_jobs}"
    websix_harfbuzz="${WEBSIX_HARFBUZZ_SRC:-${WEBSIX_CORE_SOURCES:-${websix_root}/build/sources}/$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["harfbuzz"]["directory"])' "${websix_root}/core/text-deps.json")}"
    python3 -B "${websix_root}/tests/test_webcore_fonts.py" "${websix_build}/bin/websix-fonts" "${websix_harfbuzz}"
fi
if [[ "${websix_mode}" == webcore ]]; then
    cmake --build "${websix_build}" --target WebCore WebCoreStyle WebCoreDOMAndRendering WebCoreJSBindings --parallel "${websix_jobs}"
fi
if [[ "${websix_mode}" == platform || "${websix_mode}" == webcore ]]; then
    cmake --build "${websix_build}" --target websix-platform --parallel "${websix_jobs}"
    "${websix_build}/bin/websix-platform"
fi
if [[ "${websix_mode}" == page || "${websix_mode}" == webcore || "${websix_mode}" == page-adapter-sanitize ]]; then
    websix_page_target=websix-page
    if [[ "${websix_mode}" == page-adapter-sanitize ]]; then
        websix_page_target=websix-page-adapter-sanitize
    fi
    cmake --build "${websix_build}" --target "${websix_page_target}" --parallel "${websix_jobs}"
    websix_harfbuzz="${WEBSIX_HARFBUZZ_SRC:-${WEBSIX_CORE_SOURCES:-${websix_root}/build/sources}/$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["harfbuzz"]["directory"])' "${websix_root}/core/text-deps.json")}"
    python3 -B "${websix_root}/tests/test_webcore_page.py" "${websix_build}/bin/${websix_page_target}" "${websix_harfbuzz}"
fi
if [[ "${websix_mode}" == core ]]; then
    cmake --build "${websix_build}" --target websix-render websix-scene-tests websix-memory-tests websix-scroll-tests websix-lazy-scene-tests --parallel "${websix_jobs}"
    "${websix_build}/bin/websix-scene-tests"
    "${websix_build}/bin/websix-scroll-tests"
    python3 -B "${websix_root}/tests/test_core_memory.py" "${websix_build}/bin/websix-memory-tests"
    python3 -B "${websix_root}/tests/test_core_compositor.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_render_metrics.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_loading.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_page_errors.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_gc.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_images.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_lazy_images.py" "${websix_build}/bin/websix-render" "${websix_build}/bin/websix-lazy-scene-tests"
    python3 -B "${websix_root}/tests/test_core_cache.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_bytecode.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_runloop.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_lifecycle.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_apis.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_input.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_popup.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_site_headers.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_touch.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_longpress.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_webaudio.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_geolocation.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_media.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_frames.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_priority.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_responsive.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_scroll.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_fling.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_stop.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_inner.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_select.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_download.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_auth.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_idb.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_websocket.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_sitedata.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_tiles.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_options.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_webgl_option.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_paint.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_translate.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_wasm.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_wasm_stop.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_layout_cost.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_big_sheets.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_big_blobs.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_closed_pages.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_regressions.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_white_pages.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_style_host.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_script_text.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_frame_scripts.py" "${websix_build}/bin/websix-render"
    python3 -B "${websix_root}/tests/test_core_certificates.py" "${websix_build}/bin/websix-render"
fi
