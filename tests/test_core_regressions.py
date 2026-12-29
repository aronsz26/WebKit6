from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading

from test_core_loading import ROOT, PNG_1X1
from test_core_websocket import accept, read_frame


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        s = self.server
        path = self.path
        if path == "/ready":
            if not s.started.wait(10):
                return self.send_error(504)
            return self.reply(PNG_1X1, "image/png")
        if path == "/release":
            s.release.set()
            return self.reply(b"<title>released</title>")
        if path == "/check":
            s.cookies.append(self.headers.get("Cookie", ""))
            return self.reply(b"<title>checked</title>")
        if path in ("/socket", "/late"):
            s.started.set()
            if not s.release.wait(15):
                return self.send_error(504)
            if path == "/socket":
                headers = {k.lower(): v for k, v in self.headers.items()}
                accept(self.connection, headers, cookie="late=1; Path=/")
                self.connection.settimeout(10)
                read_frame(self.connection)
                return
        if path in ("/late", "/fresh", "/once"):
            s.hits.append(path)
            return self.reply(b"ok", "text/plain", "max-age=3600")
        if path not in s.pages:
            return self.send_error(404)
        s.hits.append(path)
        self.reply(("<!doctype html>" + s.pages[path]).encode())

    def reply(self, body, kind="text/html", policy="no-store"):
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Cache-Control", policy)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def main():
    binary = str(Path(sys.argv[1]).resolve())
    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as s, tempfile.TemporaryDirectory() as tmp:
        base = f"http://127.0.0.1:{s.server_port}"
        cache = Path(tmp) / "cache"
        cache.mkdir(mode=0o700)
        s.pages, s.hits = {}, []
        threading.Thread(target=s.serve_forever, daemon=True).start()

        def run(path, actions, private=False):
            env = dict(os.environ, YOZORA_RENDER_CACHE=str(cache),
                       YOZORA_RENDER_ACTIONS=actions, YOZORA_RENDER_SETTLE_MS="100",
                       YOZORA_RENDER_WAIT_MS="0", YOZORA_RENDER_START_PRIVATE=str(int(private)))
            result = subprocess.run([binary, str(ROOT / "app/fonts"), str(ROOT / "app/ca-bundle.crt"),
                                     base + path, str(Path(tmp) / "out.png"), "320", "400"],
                                    env=env, capture_output=True, text=True, timeout=40)
            assert result.returncode == 0, result.stderr[-2500:]
            return result.stderr

        # request policy, with a cacheable control in a second process
        def fetch_page(expr):
            return ("<body>fetch<script>Promise.all([" + expr + "].map(r=>r.then(x=>x.text())))"
                    ".then(a=>{if(a.every(x=>x==='ok'))document.title='done'})</script>")

        s.pages["/write"] = fetch_page("fetch('/once',{cache:'no-store'}),fetch('/fresh')")
        s.pages["/read"] = fetch_page("fetch('/once'),fetch('/fresh'),fetch('/late')")
        run("/write", "title:done")

        # the image holds load until the request reaches the server
        def crossing(path, private):
            s.started, s.release, s.cookies = threading.Event(), threading.Event(), []
            run(path, f"title:ready;private:0;tab:{base}/release;title:done;tab:{base}/check", private)
            assert len(s.cookies) == 1, s.cookies
            return s.cookies[0]

        s.pages["/private"] = fetch_page("fetch('/late')") + "<img src=/ready onload=\"document.title='ready'\">"
        crossing("/private", True)
        run("/read", "title:done")
        assert [s.hits.count(p) for p in ("/fresh", "/once", "/late")] == [1, 2, 2], s.hits

        # an upgrade may set cookies only in its original session
        s.pages["/ws"] = """<body><script>
            const ws = new WebSocket('ws://' + location.host + '/socket');
            ws.onopen = () => { document.title='done'; ws.close(); };
            </script><img src=/ready onload="document.title='ready'">"""
        assert "late=1" in crossing("/ws", False)
        assert "late=1" not in crossing("/ws", True)

        # the second parse must leave the server title intact
        message = "client-side exception has occurred"
        s.pages["/broken"] = (f"<title>original</title><body>article<script>"
                              f"document.title='broken';document.body.textContent='{message}'</script>")
        log = run("/broken", "wait:1800;title:original")
        assert s.hits.count("/broken") == 2 and log.count("the page gave up") == 1, log[-2000:]

        # the same message must leave an edited field alone
        s.pages["/edit"] = f"""<body><input style="width:220px;height:60px"
            oninput="document.title='typed'+this.value;this.blur();document.querySelector('p').textContent='{message}'">
            <p>article</p>"""
        log = run("/edit", "tap:50,25;type:x;title:typedx;wait:4800")
        assert s.hits.count("/edit") == 1 and "the page gave up" not in log, log[-2000:]
        assert "after wait:4800 title typedx" in log, log[-2000:]
        s.shutdown()
    print("core regressions: cache policy, private responses, websocket cookies, recovery and edits")


if __name__ == "__main__":
    main()
