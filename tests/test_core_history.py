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

# entries a page makes itself: going to one of them is an event and no load, the entry of another page is a load
ONE = """<!doctype html><title>one</title><script>
addEventListener('pageshow', function() { new Image().src = '/said?one-shown' });
if (!sessionStorage.left) { sessionStorage.left = 1; setTimeout(function() { location.href = '/two' }, 300); }
</script>"""
TWO = """<!doctype html><title>two</title><p id=place style='margin-top:900px'>place</p><script>
var lines = [], steps = [];
function say(text) { new Image().src = '/said?' + encodeURIComponent(text) }
function state(name) { say(name + ' ' + location.pathname + location.search + location.hash + ' state=' + JSON.stringify(history.state) + ' length=' + history.length) }
addEventListener('popstate', function(e) { state('pop'); next() });
function next() { var step = steps.shift(); if (step) setTimeout(step, 100) }
addEventListener('load', function() { setTimeout(run, 200) });
function run() {
    state('load');
    history.pushState({ n: 1 }, '', '?a'); state('push');
    history.pushState({ n: 2 }, '', '?b'); state('push');
    history.replaceState({ n: 3 }, '', '?c'); state('replace');
    location.hash = 'place'; state('hash');
    steps = [
        function() { history.back() },
        function() { history.go(-2) },
        function() { history.forward() },
        function() { history.pushState(null, '', '?d'); state('push'); history.back() },
        function() { history.go(-2) }
    ];
    next();
}
</script>"""


# a page that only leads on, as the stories of google news do: the way back goes past it
HOME = """<!doctype html><title>home</title><script>new Image().src = '/said?home ' + history.length</script>
<a href=/read style="position:absolute;left:0;top:0;width:200px;height:100px">story</a>"""
READ = """<!doctype html><title>read</title><script>onload = function() { setTimeout(function() { location.href = '/story' }, 300) }</script>"""
STORY = """<!doctype html><title>story</title>story"""


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *arguments):
        pass

    def do_GET(self):
        requests.append(unquote(self.path))
        page = {"/one": ONE, "/two": TWO, "/home": HOME, "/read": READ, "/story": STORY}.get(self.path.split("?")[0], "")
        body = page.encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8" if page else "image/gif")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def visit(path, actions):
    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        with tempfile.TemporaryDirectory(prefix="websix-history-") as directory:
            result = subprocess.run([sys.argv[1], str(ROOT / "app/fonts"), str(ROOT / "app/ca-bundle.crt"),
                                     f"http://127.0.0.1:{server.server_address[1]}{path}", str(Path(directory) / "page.png"), "320", "480"],
                                    capture_output=True, text=True, timeout=90, env=dict(os.environ, WEBSIX_RENDER_ACTIONS=actions))
        assert result.returncode == 0, result.stderr
        return result.stderr
    finally:
        server.shutdown()


def main():
    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        with tempfile.TemporaryDirectory(prefix="websix-history-") as directory:
            environment = dict(os.environ, WEBSIX_RENDER_ACTIONS="wait:5000")
            result = subprocess.run([sys.argv[1], str(ROOT / "app/fonts"), str(ROOT / "app/ca-bundle.crt"),
                                     f"http://127.0.0.1:{server.server_address[1]}/one", str(Path(directory) / "page.png"), "320", "480"],
                                    capture_output=True, text=True, timeout=90, env=environment)
        assert result.returncode == 0, result.stderr
    finally:
        server.shutdown()
    said = [line[6:] for line in requests if line.startswith("/said?")]
    assert sorted(said) == sorted([
        "one-shown",
        "load /two state=null length=2",
        'push /two?a state={"n":1} length=3',
        'push /two?b state={"n":2} length=4',
        'replace /two?c state={"n":3} length=4',
        "hash /two?c#place state=null length=5",
        "pop /two?c#place state=null length=5",
        'pop /two?c state={"n":3} length=5',
        "pop /two state=null length=5",
        'pop /two?a state={"n":1} length=5',
        "push /two?d state=null length=4",
        'pop /two?a state={"n":1} length=4',
        "one-shown",
    ]), "\n".join(requests)
    assert [line for line in requests if line.startswith("/two")] == ["/two"], requests
    requests.clear()
    log = visit("/home", "tap:50,50;wait:2500;back;wait:1500")
    assert "websix-render: title home" in log, (log[-600:], requests)
    assert [line for line in requests if line == "/read"] == ["/read"], requests
    print("history: entries of a page, going through them without a load and leaving to another page passed")


main()
