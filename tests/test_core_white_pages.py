from concurrent.futures import ThreadPoolExecutor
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
EMPTY = "the page stays empty without its large scripts"

# the script removes the sheet if it gets through
LARGE = (
    "document.documentElement.dataset.large='ran';"
    "var sheet=document.getElementById('sheet');"
    "if(sheet)sheet.remove();\n"
    + "/*" + "x" * (256 * 1024) + "*/"
).encode()

TEXT = "The path follows the river through the trees. " * 120

PAGE = """<!doctype html>
<meta name=viewport content="width=device-width">
<title>reading</title>
<style>
html,body{margin:0;background:white;color:black}
main{font:18px/24px sans-serif;min-height:100vh}
#sheet{position:fixed;inset:0;z-index:10;background:%s}
</style>
<body>
<main>%s</main>
<a id=sheet href="#next"></a>
<script src="/large.js"></script>
</body>"""

# rollingstone.com: a page that misses a script puts an empty frame over nothing. nikkansports.com takes its body away as well
FRAME = """<!doctype html><title>frame</title><body><main>%s</main><script>
function gone(){document.body.innerHTML='<iframe src="/nothing" style="position:fixed;top:0;left:0;width:100vw;height:100vh"></iframe>';%s}
</script><script src="/large.js" onerror="gone()"></script></body>"""

# msn.com: all of it stands in shadow trees
SHADOW = """<!doctype html><title>shadow</title><body style="margin:0"><x-page></x-page><script>
document.querySelector('x-page').attachShadow({mode:'open'}).innerHTML='<p style="font:18px/24px sans-serif">%s</p>';
</script><script src="/large.js"></script></body>"""

# bmw-motorrad.com.cn: a wheel turns over a page that is there, grey boxes with a shine. a person taps on it and it is still empty
WAITING = """<!doctype html><meta name=viewport content="width=device-width"><title>waiting</title>
<style>@keyframes turn{to{transform:rotate(360deg)}} #over{position:fixed;inset:0;background:white} svg{position:absolute;left:140px;top:180px;animation:turn 1s infinite linear}
.grey{height:20px;margin:20px;background:linear-gradient(90deg,#eee,#ddd)}</style>
<body><main>%s</main><div id=over><div class=grey></div><div class=grey style="margin-top:100px"></div><svg width=40 height=40><circle cx=20 cy=20 r=18 /></svg></div><script src="/large.js"></script></body>"""

SMALL_PROBE = """;(() => JSON.stringify({ ran:document.documentElement.dataset.large === 'ran', frames:document.querySelectorAll('iframe').length, body:!!document.body }))()"""

ANIMATIONS = r"""<!doctype html>
<meta name=viewport content="width=device-width">
<title>motion</title>
<style>
@keyframes pulse{from{opacity:.2}to{opacity:.9}}
.tile{width:120px;height:60px;margin:12px}
.tile::after{
    display:block;
    content:"";
    width:100px;
    height:40px;
    background:#4488cc;
    animation:pulse 2s linear infinite alternate;
}
</style>
<body>
<p>The two boxes start with the same animation.</p>
<div id=first class="tile ad-slot"></div>
<div id=second class="tile ordinary"></div>
<div id=ad class="tile card ad-hoc"></div>
<div id=card class="tile card"></div>
<script>
const root = document.documentElement;
const first = document.getElementById('first');
const second = document.getElementById('second');

function running(element) {
    return document.getAnimations().some(animation =>
        animation.effect && animation.effect.target === element &&
        animation.effect.pseudoElement === '::after' &&
        animation.effect.getTiming().iterations === Infinity &&
        animation.playState === 'running');
}

document.body.offsetHeight;
root.dataset.before = JSON.stringify([running(first), running(second)]);
</script>
<script src="/large.js"></script>
</body>"""

SHEET_PROBE = r"""
;(() => {
    const sheet = document.getElementById('sheet');
    const main = document.querySelector('main');
    const stack = document.elementsFromPoint(innerWidth / 2, innerHeight / 2);
    return JSON.stringify({
        ran:document.documentElement.dataset.large === 'ran',
        sheet:!!sheet && stack[0] === sheet,
        text:!!main && main.innerText.length > 1000 && stack.includes(main),
        color:sheet ? getComputedStyle(sheet).backgroundColor : ''
    });
})()
"""

ANIMATION_PROBE = r"""
;(() => {
    const first = document.getElementById('first');
    const second = document.getElementById('second');

    function state(element) {
        const moving = document.getAnimations().filter(animation =>
            animation.effect && animation.effect.target === element &&
            animation.effect.pseudoElement === '::after' &&
            animation.effect.getTiming().iterations === Infinity);
        return {
            name:getComputedStyle(element, '::after').animationName,
            running:moving.some(animation => animation.playState === 'running'),
            advanced:moving.some(animation => animation.currentTime > 0)
        };
    }

    // a later box must get the same rule
    const later = first.cloneNode(false);
    later.id = 'third';
    document.body.appendChild(later);
    document.body.offsetHeight;

    return JSON.stringify({
        ran:document.documentElement.dataset.large === 'ran',
        before:JSON.parse(document.documentElement.dataset.before),
        first:state(first),
        second:state(second),
        later:state(later),
        card:state(document.getElementById('card')),
        hoc:state(document.getElementById('ad'))
    });
})()
"""

PAGES = {
    "/sheet": (PAGE % ("white", TEXT)).encode(),
    "/link": (PAGE % ("transparent", TEXT)).encode(),
    "/motion": ANIMATIONS.encode(),
    "/frame": (FRAME % (TEXT, "")).encode(),
    "/bodyless": (FRAME % (TEXT, "document.documentElement.appendChild(document.querySelector('iframe'));document.body.remove()")).encode(),
    "/nothing": b"<!doctype html><title>nothing</title>",
    "/shadow": (SHADOW % TEXT).encode(),
    "/waiting": (WAITING % TEXT).encode(),
}


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.0"

    def log_message(self, *arguments):
        pass

    def do_GET(self):
        if self.path == "/large.js":
            body = LARGE
            kind = "text/javascript"
        elif self.path in PAGES:
            body = PAGES[self.path]
            kind = "text/html; charset=utf-8"
        else:
            self.send_error(404)
            return

        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            # the limit may stop the transfer at the headers
            pass


def visit(binary, url, script, settle, tap=False):
    with tempfile.TemporaryDirectory(prefix="yozora-white-") as directory:
        probe = Path(directory) / "probe.js"
        probe.write_text(script)
        environment = dict(os.environ,
                           YOZORA_DEVICE_MEMORY_MB="503",
                           YOZORA_SCRIPT_KB="64",
                           YOZORA_SCRIPT_OWN_KB="64",
                           YOZORA_RENDER_SETTLE_MS=str(settle),
                           YOZORA_RENDER_WAIT_MS="0",
                           YOZORA_RENDER_SCRIPT=str(probe))
        if tap:
            environment.update(YOZORA_RENDER_SETTLE_MS="300", YOZORA_RENDER_ACTIONS=f"tap:160,300;wait:{settle}")
        result = subprocess.run(
            [binary, str(ROOT / "app/fonts"), str(ROOT / "app/ca-bundle.crt"),
             url, str(Path(directory) / "page.png"), "320", "400"],
            capture_output=True, text=True,
            timeout=settle / 1000 + 6, env=environment)
        log = result.stderr
        assert result.returncode == 0, log[-3000:]
        assert "skipped a script of" in log, log[-3000:]
        found = re.search(r"^yozora-render: script result (.*)$",
                          log, re.MULTILINE)
        assert found and found.group(1).startswith("{"), log[-3000:]
        data = json.loads(found.group(1))
        assert not data["ran"], data
        return data, log


def main():
    binary = str(Path(sys.argv[1]).resolve())
    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_address[1]}"
        try:
            with ThreadPoolExecutor(6) as pool:
                frame, bodyless, shadow, waiting, tapped, used = pool.map(
                    lambda case: visit(binary, url + case[0], SMALL_PROBE, *case[1:]),
                    (("/frame", 6700), ("/bodyless", 6700), ("/shadow", 15000), ("/waiting", 6700), ("/waiting", 6700, True), ("/shadow", 15000, True)))
            assert waiting[1].count(EMPTY) == 1 and tapped[1].count(EMPTY) == 1, (waiting[1][-1500:], tapped[1][-1500:])
            assert EMPTY not in used[1], used
            assert frame[0]["frames"] == 1 and frame[1].count(EMPTY) == 1, frame
            assert not bodyless[0]["body"] and bodyless[1].count(EMPTY) == 1, bodyless
            assert EMPTY not in shadow[1], shadow

            # the sheet must be found at the four second check and the look after it
            sheet, log = visit(binary, url + "/sheet", SHEET_PROBE, 6700)
            assert sheet["sheet"] and sheet["text"], sheet
            assert sheet["color"] == "rgb(255, 255, 255)", sheet
            assert log.count(EMPTY) == 1, log[-3000:]

            # keep the link through the last check at fourteen seconds
            link, log = visit(binary, url + "/link", SHEET_PROBE, 15000)
            assert link["sheet"] and link["text"], link
            assert link["color"] == "rgba(0, 0, 0, 0)", link
            assert EMPTY not in log, log[-3000:]

            motion, log = visit(binary, url + "/motion",
                                ANIMATION_PROBE, 2000)
            assert motion["before"] == [True, True], motion
            for name in ("first", "later"):
                assert motion[name]["name"] == "none", motion
                assert not motion[name]["running"], motion
            for name in ("second", "card", "hoc"):
                assert motion[name]["name"] == "pulse", motion
                assert motion[name]["running"], motion
                assert motion[name]["advanced"], motion
        finally:
            server.shutdown()

    print("core white pages: sheet detected, transparent link and shadow text accepted, empty frame detected, "
          "advertising animation stopped, ordinary animation running")


if __name__ == "__main__":
    main()
