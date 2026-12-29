from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import threading

ROOT = Path(__file__).resolve().parent.parent
FRAMES = 4

# a large script in every frame: the page and two of its frames run it. a small one runs everywhere, and what the frames show stays
COUNT = "var r=top.document.documentElement.dataset;r.%s=(+r.%s||0)+1;\n"
LARGE = (COUNT % ("large", "large")).encode() + b"/*" + b"x" * (128 * 1024) + b"*/"
SMALL = (COUNT % ("small", "small")).encode()
SCRIPTS = "<script src=/large.js></script><script src=/small.js></script>"
PAGES = {
    "/": "<!doctype html><title>frames</title><p>page</p>" + SCRIPTS + "<iframe src=/frame></iframe>" * FRAMES,
    "/frame": "<!doctype html><p>frame</p>" + SCRIPTS,
}
PROBE = """;(() => {
    const seen = document.documentElement.dataset, frames = Array.from(document.querySelectorAll('iframe'));
    return JSON.stringify({ large:+seen.large, small:+seen.small, text:frames.filter(f => f.contentDocument.body.innerText.trim() === 'frame').length });
})()"""


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *arguments):
        pass

    def do_GET(self):
        body, kind = {"/large.js": (LARGE, "text/javascript"), "/small.js": (SMALL, "text/javascript")}.get(
            self.path, (PAGES.get(self.path, "").encode(), "text/html"))
        self.send_response(200 if body else 404)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)


def visit(binary, port, memory):
    with tempfile.TemporaryDirectory(prefix="websix-frames-") as directory:
        probe = Path(directory) / "probe.js"
        probe.write_text(PROBE)
        environment = dict(os.environ, WEBSIX_DEVICE_MEMORY_MB=memory, WEBSIX_SCRIPT_KB="64", WEBSIX_SCRIPT_OWN_KB="256",
                           WEBSIX_SCRIPT_PAGE_KB="4000", WEBSIX_SCRIPT_OWN_PAGE_KB="4000", WEBSIX_RENDER_SITE_DATA=directory,
                           WEBSIX_RENDER_SETTLE_MS="500", WEBSIX_RENDER_SCRIPT=str(probe), NO_PROXY="127.0.0.1", no_proxy="127.0.0.1")
        result = subprocess.run([binary, str(ROOT / "app/fonts"), str(ROOT / "app/ca-bundle.crt"), f"http://127.0.0.1:{port}/",
                                 str(Path(directory) / "page.png"), "320", "400"], capture_output=True, text=True, timeout=20, env=environment)
        found = re.search(r"^websix-render: script result (.*)$", result.stderr, re.MULTILINE)
        assert result.returncode == 0 and found, result.stderr[-3000:]
        return json.loads(found.group(1))


def main():
    binary = str(Path(sys.argv[1]).resolve())
    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        data = visit(binary, server.server_address[1], "1024")
        server.shutdown()
    assert data == {"large": 3, "small": FRAMES + 1, "text": FRAMES}, data
    print("core frame scripts: a large script runs in the page and two of its four frames, a small one everywhere")


if __name__ == "__main__":
    main()
