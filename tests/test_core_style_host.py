from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parent.parent

# exactly 128 kib, between the two limits
MARK = b"document.documentElement.dataset.large='ran';\n"
LARGE = MARK + b"/*" + b"x" * (128 * 1024 - len(MARK) - 4) + b"*/"

# none of these count as reading text
IGNORED = (
    '<script type="application/json">"' + "a" * 800 + '"</script>'
    "<style>/*" + "b" * 800 + "*/</style>"
    "<noscript>" + "c" * 800 + "</noscript>"
)

CASES = {
    "/empty": (IGNORED, True, True),
    "/short": ("<p>" + "x" * 599 + "</p>", True, True),
    "/text": ("<p>" + "x" * 600 + "</p>", True, False),
    "/plain": ("", False, False),
}

PROBE = r"""
;(() => {
    const root = document.documentElement;
    const text = document.querySelector('p');
    return JSON.stringify({
        ran:root.dataset.large === 'ran',
        event:root.dataset.event || '',
        letters:text ? text.textContent.length : 0,
        styled:getComputedStyle(document.body).marginLeft === '13px'
    });
})()
"""


def page(path, port):
    content, styled, _ = CASES[path]
    host = f"http://localhost:{port}"
    link = (f'<link rel="stylesheet" href="{host}/site.css">'
            if styled else "")

    # create the request only after the body text exists
    return (
        "<!doctype html><html><head><title>reading</title>"
        + link
        + "</head><body>"
        + content
        + "<script>"
        "const root=document.documentElement;"
        "const s=document.createElement('script');"
        "s.onload=function(){root.dataset.event='load'};"
        "s.onerror=function(){root.dataset.event='error'};"
        f"s.src='{host}/large.js';"
        "document.body.appendChild(s);"
        "</script></body></html>"
    ).encode()


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.0"

    def log_message(self, *arguments):
        pass

    def do_GET(self):
        port = self.server.server_address[1]
        host = self.headers.get("Host", "")

        if self.path in CASES and host == f"127.0.0.1:{port}":
            body = page(self.path, port)
            kind = "text/html; charset=utf-8"
        elif self.path == "/site.css" and host == f"localhost:{port}":
            body = b"body{margin-left:13px}"
            kind = "text/css"
        elif self.path == "/large.js" and host == f"localhost:{port}":
            body = LARGE
            kind = "text/javascript"
        else:
            self.send_error(404)
            return

        self.server.requests.append((host, self.path))
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            # the limit may stop the transfer at the headers
            pass


def visit(binary, server, path, deadline):
    port = server.server_address[1]
    url = f"http://127.0.0.1:{port}{path}"
    server.requests.clear()

    with tempfile.TemporaryDirectory(prefix="websix-style-") as directory:
        probe = Path(directory) / "probe.js"
        probe.write_text(PROBE)
        environment = dict(os.environ,
                           WEBSIX_DEVICE_MEMORY_MB="503",
                           WEBSIX_SCRIPT_KB="64",
                           WEBSIX_SCRIPT_OWN_KB="256",
                           WEBSIX_SCRIPT_PAGE_KB="600",
                           WEBSIX_SCRIPT_OWN_PAGE_KB="1024",
                           WEBSIX_RENDER_SITE_DATA=directory,
                           WEBSIX_RENDER_SETTLE_MS="100",
                           WEBSIX_RENDER_WAIT_MS="0",
                           WEBSIX_RENDER_SCRIPT=str(probe),
                           NO_PROXY="localhost,127.0.0.1",
                           no_proxy="localhost,127.0.0.1")
        remaining = deadline - time.monotonic()
        assert remaining > 0, (path, "time limit")
        result = subprocess.run(
            [binary, str(ROOT / "app/fonts"), str(ROOT / "app/ca-bundle.crt"),
             url, str(Path(directory) / "page.png"), "320", "400"],
            capture_output=True, text=True,
            timeout=min(4, remaining), env=environment)

        log = result.stderr
        assert result.returncode == 0, (path, log[-3000:])
        found = re.search(r"^websix-render: script result (.*)$",
                          log, re.MULTILINE)
        assert found and found.group(1).startswith("{"), (path, log[-3000:])
        data = json.loads(found.group(1))

        _, styled, ran = CASES[path]
        requests = list(server.requests)
        remote = f"localhost:{port}"
        assert (remote, "/large.js") in requests, (path, requests)
        assert ((remote, "/site.css") in requests) == styled, (path, requests)
        assert data["styled"] == styled, (path, data)
        assert data["letters"] == {
            "/short": 599, "/text": 600
        }.get(path, 0), (path, data)
        assert data["ran"] == ran, (path, data, log[-3000:])
        assert data["event"] == ("load" if ran else "error"), (path, data)

        skipped = "skipped a script of 128 KB or more from localhost"
        if ran:
            assert "skipped a script of" not in log, (path, log[-3000:])
        else:
            assert skipped in log, (path, log[-3000:])


def main():
    binary = str(Path(sys.argv[1]).resolve())
    started = time.monotonic()
    deadline = started + 14

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        server.requests = []
        threading.Thread(target=server.serve_forever,
                         kwargs={"poll_interval": 0.05},
                         daemon=True).start()
        try:
            for path in CASES:
                visit(binary, server, path, deadline)
        finally:
            server.shutdown()

    elapsed = time.monotonic() - started
    assert elapsed < 15, elapsed
    print(f"core style host: empty and 599 accepted, "
          f"600 and unrelated host refused in {elapsed:.1f} s")


if __name__ == "__main__":
    main()
