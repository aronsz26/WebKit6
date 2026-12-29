"""a page that is closed has to go: kept answers of querySelectorAll and the functions WebAssembly was given held it whole"""
import base64
from http.server import ThreadingHTTPServer
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import threading

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_core_layout_cost as base
from wasm_builder import CALL, EXTERNREF, I32, LOCAL_GET, Module


def module():
    m = Module()
    m.import_func("page", "give", [I32], [I32])
    m.import_func("page", "keep", [EXTERNREF], [])
    m.func([I32], [I32], LOCAL_GET(0) + CALL(0), export="ask")
    m.func([EXTERNREF], [], LOCAL_GET(0) + CALL(1), export="hand")
    return base64.b64encode(m.build()).decode()


WASM = """
const bytes = Uint8Array.from(atob('%s'), c => c.charCodeAt(0));
const kept = [];
const made = new WebAssembly.Instance(new WebAssembly.Module(bytes), {page: {give: x => x + document.images.length, keep: x => { kept.push(x); }}});
window.made = made;
made.exports.hand(document.body);
made.exports.hand({page: window});
document.title = 'wasm ' + made.exports.ask(41) + ' ' + (kept[0] === document.body);
"""

HTML = "<!doctype html><title>%s</title><p>one</p><video></video><img src='data:,'><script>%s</script>"


def main():
    wasm = WASM % module()
    pages = {
        # the title comes first, a change of the page throws the kept answer away
        "query": HTML % ("query", "document.title = 'query 11'; setTimeout(() => { if (document.querySelectorAll('video').length + document.body.querySelectorAll('p').length !== 2) throw 0; }, 300)"),
        "wasm": HTML % ("wasm", wasm),
        # what a frame made is used after it is gone, only the page on top ends it
        "frame": HTML % ("frame", "const f = document.createElement('iframe'); document.body.append(f); const W = f.contentWindow.WebAssembly;"
                         + "{" + wasm.replace("WebAssembly.", "W.") + "} f.remove(); setTimeout(() => { document.title = 'frame ' + made.exports.ask(6); }, 700)"),
    }
    base.PAGES = {"/" + name: ("text/html; charset=utf-8", text.encode()) for name, text in pages.items()}
    base.PAGES["/"] = ("text/html", b"<!doctype html><title>front</title>front")
    wanted = {"query": "query 11", "wasm": "wasm 42 true", "frame": "frame 7"}
    binary = str(Path(sys.argv[1]).resolve())
    with ThreadingHTTPServer(("127.0.0.1", 0), base.Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_address[1]}/"
        for name, title in wanted.items():
            with tempfile.TemporaryDirectory(prefix="websix-closed-") as directory:
                environment = dict(os.environ, WEBSIX_DEVICE_MEMORY_MB="1010", WEBSIX_RENDER_SETTLE_MS="300", WEBSIX_RENDER_TAB_MS="2500",
                                   WEBSIX_RENDER_ACTIONS=f"tab:{url}{name};memory")
                result = subprocess.run([binary, str(base.ROOT / "app/fonts"), str(base.ROOT / "app/ca-bundle.crt"), url, str(Path(directory) / "page.png")],
                                        capture_output=True, text=True, timeout=40, env=environment)
            log = result.stderr
            assert result.returncode == 0, log[-3000:]
            assert f"second tab title at the end {title}\n" in log, log[-3000:]
            assert "HOLDS document_count" in log, log[-3000:]
            # webassembly lets go when memory is swept, the rest goes with the first collection
            kinds = "CLOSED|DOCUMENT" if name == "query" else "DOCUMENT"
            left = re.findall(rf"^(?:{kinds}) {re.escape(url)}{name}\b.*$", log, re.MULTILINE)
            assert not left, (name, left)
            guarded = int(re.search(r"HOLDS javascript_gc_protected_object_count (\d+)", log)[1])
            assert guarded < 4, (name, guarded)
    print(f"core closed pages: {len(wanted)} pages are gone after their tab")


if __name__ == "__main__":
    main()
