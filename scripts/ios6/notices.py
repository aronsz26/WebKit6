"""collect notices from the release sources"""
import os
import re
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[2]
src = Path(os.environ["WEBSIX_CORE_SOURCES"])
wk = Path(os.getenv("WEBSIX_WEBKIT_SRC", src / "webkitgtk-2.54.3")) / "Source"
llvm = Path(os.getenv("WEBSIX_LLVM_SRC", src / "llvm-project-23.1.1"))
out = sys.stdout.buffer

def add(name, data):
    if not data.strip():
        raise ValueError(name)
    out.write(b"\n=== " + str(name).encode() + b" ===\n\n" + data + b"\n")

add("WebKit6", (root / "NOTICE").read_bytes())
for name in ("NOTICE-Readability.txt", "LICENSE-Roboto.txt"):
    add(name, (root / "app" / name).read_bytes())
for name in """
icu-78.3/icu/LICENSE curl-8.23.0/COPYING openssl-3.5.8/LICENSE.txt
brotli-1.2.0/LICENSE nghttp2-1.70.0/COPYING libpsl-0.23.3/LICENSE
libxml2-2.15.4/Copyright
libjpeg-turbo-3.1.2/LICENSE.md libjpeg-turbo-3.1.2/README.ijg
libpng-1.6.59/LICENSE libwebp-1.6.0/COPYING libwebp-1.6.0/PATENTS
freetype-2.15.0/LICENSE.TXT freetype-2.15.0/docs/FTL.TXT
freetype-2.15.0/src/bdf/README freetype-2.15.0/src/pcf/README
harfbuzz-14.6.0/COPYING zlib-ng-2.3.3/LICENSE.md zlib-1.3.2/LICENSE
""".split():
    add(name, (src / name).read_bytes())
for name in ("libcxx", "libcxxabi"):
    for file in ("LICENSE.TXT", "CREDITS.TXT"):
        add(name, (llvm / name / file).read_bytes())
for name in ("dict.c", "list.c"):
    data = (src / "libxml2-2.15.4" / name).read_bytes()
    add(name, data[:data.index(b"*/") + 2])

for name in ("WebCore/LICENSE-APPLE", "WebCore/LICENSE-LGPL-2", "WebCore/LICENSE-LGPL-2.1",
             "JavaScriptCore/COPYING.LIB", "ThirdParty/skia/LICENSE",
             "ThirdParty/skia/modules/skcms/LICENSE", "bmalloc/mimalloc/mimalloc/LICENSE"):
    if not (wk / name).read_bytes().strip():
        raise ValueError(name)

# thousands of files carry the same few texts: every text once, with everybody who signed it
texts = {}
for tree in (root / "core/webcore", wk / "WebCore", wk / "JavaScriptCore",
             wk / "WTF", wk / "bmalloc", wk / "ThirdParty/skia", src / "harfbuzz-14.6.0/src"):
    if not tree.is_dir():
        raise FileNotFoundError(tree)
    for path in sorted(tree.rglob("*")):
        if path.is_symlink() or not path.is_file():
            continue
        if path.name.startswith(("LICENSE", "COPYING", "NOTICE")):
            add(tree.name + "/" + path.relative_to(tree).as_posix(), path.read_bytes())
        elif path.suffix in (".h", ".hpp", ".c", ".cpp", ".mm", ".m", ".cc", ".inl", ".js", ".S", ".css"):
            with path.open("rb") as f:
                # this one has a notice of its own far down
                data = f.read() if path.name == "simdutf_impl.h" else f.read(8192)
            for block in re.findall(rb"/\*.*?\*/|(?:^[ \t]*//[^\n]*\n)+", data, re.S | re.M):
                if b"copyright" not in block.lower():
                    continue
                names, rest = [], []
                for line in block.splitlines():
                    line = re.sub(rb"^[\s/*#;!-]+|[\s*/-]+$", b"", line)
                    if re.match(rb"(portions )?(\(c\)|copyright|\xc2\xa9)", line, re.I) and re.search(rb"\d{4}|\(c\)", line, re.I):
                        names.append(line)
                    elif line:
                        rest.append(line)
                key = re.sub(rb"\W+", b" ", b" ".join(rest)).lower().strip()
                texts.setdefault(key, (set(), b"\n".join(rest)))[0].update(names)
add("notices in the source files", b"\n\n---\n\n".join(b"\n".join(sorted(n)) + b"\n\n" + t for n, t in (texts[k] for k in sorted(texts))))
