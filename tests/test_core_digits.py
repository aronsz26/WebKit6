from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
from urllib.parse import unquote

ROOT = Path(__file__).resolve().parent.parent
requests = []

# digits have a width in every generic family and in the default one, the color font has empty ones
PAGE = """<!doctype html><title>digits</title><body><script>
['', 'serif', 'cursive', 'sans-serif', 'monospace', 'Georgia, serif'].forEach(function(family) {
    var span = document.createElement('span');
    span.style.fontFamily = family;
    span.style.fontSize = '20px';
    document.body.appendChild(span);
    var widths = ['0123456789', '\u263a\ufe0f'].map(function(text) { span.textContent = text; return Math.round(span.offsetWidth) });
    new Image().src = '/said?' + encodeURIComponent(family + '|' + widths);
});
</script>"""


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *arguments):
        pass

    def do_GET(self):
        requests.append(unquote(self.path))
        page = PAGE if self.path == "/" else ""
        body = page.encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8" if page else "image/gif")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def main():
    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        with tempfile.TemporaryDirectory(prefix="websix-digits-") as directory:
            environment = dict(os.environ, WEBSIX_RENDER_ACTIONS="wait:500")
            result = subprocess.run([sys.argv[1], str(ROOT / "app/fonts"), str(ROOT / "app/ca-bundle.crt"),
                                     f"http://127.0.0.1:{server.server_address[1]}/", str(Path(directory) / "page.png"), "320", "480"],
                                    capture_output=True, text=True, timeout=90, env=environment)
        assert result.returncode == 0, result.stderr
    finally:
        server.shutdown()
    said = [line[6:] for line in requests if line.startswith("/said?")]
    assert len(said) == 6, requests
    for line in said:
        family, widths = line.split("|")
        assert int(widths.split(",")[0]) > 60, line
    print("digits: every generic family has them")


main()
