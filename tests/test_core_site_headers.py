from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import base64
import os
from pathlib import Path
import ssl
import subprocess
import sys
import tempfile
import threading

ROOT = Path(__file__).resolve().parent.parent


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        agent = self.headers.get("User-Agent", "")
        self.server.requests.append((self.path, agent))
        self.server.custom.append((self.path, self.headers.get("X-Yozora-Test")))
        self.server.auth.append((self.path, self.headers.get("Authorization")))
        if self.path == "/redirect":
            self.send_response(302)
            self.send_header("Location", self.server.destination)
            self.end_headers()
            return
        body = b"<title>loaded</title><script>document.title=navigator.userAgent; if(location.pathname==='/custom') fetch('/echo')</script>"
        if self.path == "/pad":
            body = b"""<script>
const pad = navigator.getGamepads()[0];
document.title = 'pad ' + pad.axes[1] + ' ' + pad.buttons[0].pressed;
</script>"""
        elif self.path == "/isolated":
            body = b"<script>document.title='isolated '+crossOriginIsolated</script>"
        elif self.path == "/locks":
            body = b"""<script>
(async () => {
    if (crossOriginIsolated !== false) throw Error('unexpected isolation');
    await navigator.locks.request('save', async lock => {
        if (!lock) throw Error('missing lock');
        await navigator.locks.request('save', {ifAvailable:true}, other => {
            if (other) throw Error('duplicate owner');
        });
    });
    await navigator.locks.request('save', {ifAvailable:true}, lock => {
        if (lock) document.title = 'save lock released';
    });
})();
</script>"""
        elif self.path == "/desktop":
            expected = base64.b64encode(agent.encode()).decode()
            body = f"<script>document.title=navigator.platform+' '+(navigator.userAgent===atob('{expected}'))</script>".encode()
        elif self.path == "/iframe":
            body = f'<iframe src="{self.server.other}/frame"></iframe>'.encode()
        elif self.path == "/frame":
            body = f'<script>fetch("{self.server.other}/from-frame", {{mode: "no-cors"}})</script>'.encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        if self.path == "/isolated":
            self.send_header("Cross-Origin-Opener-Policy", "same-origin")
            self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


with tempfile.TemporaryDirectory() as directory:
    key, cert = (Path(directory) / name for name in ("key.pem", "cert.pem"))
    subprocess.run(["openssl", "req", "-x509", "-nodes", "-newkey", "rsa:2048", "-days", "1",
                    "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost",
                    "-keyout", str(key), "-out", str(cert)], check=True, capture_output=True)
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.load_cert_chain(cert, key)
    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as first, ThreadingHTTPServer(("127.0.0.1", 0), Handler) as second:
        for server in (first, second):
            server.requests = []
            server.custom = []
            server.auth = []
            server.socket = tls.wrap_socket(server.socket, server_side=True)
            threading.Thread(target=server.serve_forever, daemon=True).start()
        origin = f"https://localhost:{first.server_port}"
        first.other = f"https://localhost:{second.server_port}"
        second.other = origin
        first.destination = first.other + "/landing"
        agent = "Yozora-Site-Test/1"
        environment = dict(os.environ, YOZORA_RENDER_HEADER_ORIGIN=origin,
                           YOZORA_RENDER_HEADER_NAME="User-Agent", YOZORA_RENDER_HEADER_VALUE=agent)

        def run(path, **overrides):
            return subprocess.run([sys.argv[1], str(ROOT / "app/fonts"), str(cert), origin + path,
                                   str(Path(directory) / "page.png")],
                                  env=dict(environment, **overrides), capture_output=True, text=True, timeout=60)

        try:
            isolated = run("/isolated")
            assert isolated.returncode == 0 and "title isolated true" in isolated.stderr, isolated.stderr
            locks = run("/locks")
            assert locks.returncode == 0 and "title save lock released" in locks.stderr, locks.stderr
            pad = run("/pad", YOZORA_RENDER_GAMEPAD="1")
            assert pad.returncode == 0 and "title pad -0.5 true" in pad.stderr, pad.stderr
            desktop = run("/desktop", YOZORA_RENDER_DESKTOP="1", YOZORA_RENDER_HEADER_DISABLED="1")
            ua = first.requests[-1][1]
            assert "Macintosh" in ua and "Mobile/" not in ua and "title MacIntel true" in desktop.stderr, desktop.stderr
            direct = run("/")
            assert direct.returncode == 0 and f"title {agent}" in direct.stderr, direct.stderr
            redirect = run("/redirect")
            assert redirect.returncode == 0, redirect.stderr
            assert ("/", agent) in first.requests and ("/redirect", agent) in first.requests, first.requests
            assert any(path == "/landing" and value and agent not in value for path, value in second.requests), second.requests
            custom = run("/custom", YOZORA_RENDER_HEADER_NAME="X-Yozora-Test", YOZORA_RENDER_HEADER_VALUE="scope")
            assert custom.returncode == 0 and ("/echo", "scope") in first.custom, (first.custom, custom.stderr)
            global_agent = "Yozora-Global-Test/1"
            scoped = run("/redirect", YOZORA_RENDER_GLOBAL_AGENT=global_agent)
            assert scoped.returncode == 0 and f"title {global_agent}" in scoped.stderr, scoped.stderr
            assert first.requests[-1] == ("/redirect", agent), first.requests
            assert second.requests[-1] == ("/landing", global_agent), second.requests
            disabled = run("/", YOZORA_RENDER_GLOBAL_AGENT=global_agent, YOZORA_RENDER_HEADER_DISABLED="1")
            assert disabled.returncode == 0 and f"title {global_agent}" in disabled.stderr, disabled.stderr
            assert first.requests[-1] == ("/", global_agent), first.requests

            auth = run("/custom", YOZORA_RENDER_HEADER_NAME="Authorization", YOZORA_RENDER_HEADER_VALUE="Bearer test")
            assert auth.returncode == 0 and ("/echo", "Bearer test") in first.auth, (first.auth, auth.stderr)
            redirected_auth = run("/redirect", YOZORA_RENDER_HEADER_NAME="Authorization", YOZORA_RENDER_HEADER_VALUE="Bearer test")
            assert redirected_auth.returncode == 0 and second.auth[-1] == ("/landing", None), second.auth

            frame = run("/iframe", YOZORA_RENDER_HEADER_NAME="Authorization", YOZORA_RENDER_HEADER_VALUE="Bearer test")
            assert frame.returncode == 0 and ("/from-frame", None) in first.auth, (first.auth, frame.stderr)

            for overrides in ({"YOZORA_RENDER_HEADER_NAME": "Cookie"},
                              {"YOZORA_RENDER_HEADER_NAME": "Authorization", "YOZORA_RENDER_HEADER_ORIGIN": ""},
                              {"YOZORA_RENDER_HEADER_NAME": "user-agent", "YOZORA_RENDER_HEADER_ORIGIN": "",
                               "YOZORA_RENDER_GLOBAL_AGENT": global_agent},
                              {"YOZORA_RENDER_HEADER_VALUE": "unsafe\r\nX-Test: injected"},
                              {"YOZORA_RENDER_HEADER_ORIGIN": origin + "/path"}):
                result = run("/", **overrides)
                assert result.returncode == 2 and "site header refused" in result.stderr, result.stderr
        finally:
            first.shutdown()
            second.shutdown()

print("site headers: scoped and global rules, disabled rules, redirect isolation and invalid rules")
