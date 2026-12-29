from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading

ROOT = Path(__file__).resolve().parent.parent
requests = []


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *arguments):
        pass

    def do_GET(self):
        requests.append(self.path)
        if self.path == "/":
            body = b"""<!doctype html><title>waiting</title>
<button style='position:absolute;left:10px;top:10px;width:200px;height:60px'
onclick="window.open('/login', 'login', 'width=300,height=400')">sign in</button>
<a href='/login' target='login' style='position:absolute;left:10px;top:90px;width:200px;height:60px'>sign in</a>
<button style='position:absolute;left:10px;top:170px;width:200px;height:60px'
onclick="window.open('/isolated', 'isolated', 'noopener')">isolated</button>
<a href='/isolated' target='isolated' rel='noopener' style='position:absolute;left:10px;top:250px;width:200px;height:60px'>isolated</a>
<form action='/login' method='post' target='_blank' rel='opener'><input type='hidden' name='ticket' value='42'>
<button style='position:absolute;left:10px;top:330px;width:200px;height:60px'>submit</button></form>
<a href='/login' target='_blank' rel='opener' style='position:absolute;left:10px;top:410px;width:200px;height:60px'>open sign in</a>
<script>window.addEventListener('message', function(e) {
    if (e.origin === location.origin && e.data === 'signed in') document.title = e.data;
});</script>"""
        elif self.path == "/isolated":
            body = b"""<!doctype html><title>isolated</title><script>
fetch('/proof?opener=' + (window.opener ? 'present' : 'null')).then(function(){ window.close(); });
</script>"""
        else:
            body = b"""<!doctype html><title>login</title><script>
if (window.opener) window.opener.postMessage('signed in', location.origin);
window.close();
</script>"""
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        length = int(self.headers.get("Content-Length", "0"))
        requests.append("POST " + self.path + " " + self.rfile.read(length).decode("ascii"))
        body = b"""<!doctype html><title>login</title><script>
if (window.opener) window.opener.postMessage('signed in', location.origin);
window.close();
</script>"""
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def main():
    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        for tap in ("50,25", "50,105", "50,345", "50,430"):
            requests.clear()
            with tempfile.TemporaryDirectory(prefix="websix-popup-") as directory:
                environment = dict(os.environ, WEBSIX_RENDER_POPUPS="1", WEBSIX_RENDER_ACTIONS=f"tap:{tap};wait:1000")
                result = subprocess.run([sys.argv[1], str(ROOT / "app/fonts"), str(ROOT / "app/ca-bundle.crt"),
                                         f"http://127.0.0.1:{server.server_address[1]}/", str(Path(directory) / "page.png"), "320", "480"],
                                        capture_output=True, text=True, timeout=90, env=environment)
            assert result.returncode == 0, result.stderr
            assert "websix-render: title signed in" in result.stderr, result.stderr
            assert "websix-render: popup closed" in result.stderr, result.stderr
            if tap == "50,345":
                assert "POST /login ticket=42" in requests, requests
        for tap in ("50,185", "50,265"):
            requests.clear()
            with tempfile.TemporaryDirectory(prefix="websix-popup-isolated-") as directory:
                environment = dict(os.environ, WEBSIX_RENDER_POPUPS="1", WEBSIX_RENDER_ACTIONS=f"tap:{tap};wait:1000")
                result = subprocess.run([sys.argv[1], str(ROOT / "app/fonts"), str(ROOT / "app/ca-bundle.crt"),
                                         f"http://127.0.0.1:{server.server_address[1]}/", str(Path(directory) / "page.png"), "320", "480"],
                                        capture_output=True, text=True, timeout=90, env=environment)
            assert result.returncode == 0 and "/proof?opener=null" in requests, (requests, result.stderr)
    finally:
        server.shutdown()
    print("core popup: a login window sends its result to the opener and closes")


if __name__ == "__main__":
    main()
