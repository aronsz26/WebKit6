#!/usr/bin/env bash
set -euo pipefail

websix_text_prefix="${1:?usage: check_text_woff2.sh TEXT_PREFIX}"
websix_nm="${WEBSIX_TEXT_NM:-llvm-nm}"
websix_archive="${websix_text_prefix}/lib/libfreetype.a"
[[ -f "${websix_archive}" ]] || { echo "webkit6: missing ${websix_archive}, run scripts/build_text_deps.sh" >&2; exit 1; }
websix_symbols="$("${websix_nm}" -u "${websix_archive}")" || { echo "webkit6: cannot inspect ${websix_archive}" >&2; exit 1; }
if [[ "${websix_symbols}" != *BrotliDecoderDecompress* ]]; then
    echo "webkit6: ${websix_archive} lacks WOFF2 support, rebuild it with scripts/build_text_deps.sh" >&2
    exit 1
fi
