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
FILL = b"/*" + b"x" * (60 * 1024) + b"*/\n"


def script(name, text, late):
    # the function is parsed when it is called, long after the script came
    return (b"window.r=window.r||{};r['%s']='" % name + text + b"';\n" + FILL
            + b"window.late=window.late||{};late['%s']=function(){return '" % name + late + b"'};\n")


u = lambda text: text.encode("utf-8")
ALL = "".join(chr(c) for c in range(0xA0, 0x100))
SCRIPTS = {
    "ascii": (script(b"ascii", b"plain", b"end"), "plain", "end"),
    "one": (script(b"one", b"plain", u("©")), "plain", "©"),
    "latin": (script(b"latin", u(ALL), u("äöüß")), ALL, "äöüß"),
    "bom": (b"\xef\xbb\xbf" + script(b"bom", u("é"), u("ñ")), "é", "ñ"),
    "wide": (script(b"wide", u("é€日本"), u("😀ü")), "é€日本", "😀ü"),
    "broken": (script(b"broken", b"a\xc3(b", b"\xe9!"), "a\ufffd(b", "\ufffd!"),
    "cut": (script(b"cut", u("ü"), u("ö")) + b"//\xc3", "ü", "ö"),
    "control": (script(b"control", b"\xc2\x85", b"\xc2\x80"), "\x85", "\x80"),
}
# not utf-8: the same bytes mean something else, and as a module they are utf-8 all the same
OLD = script(b"old", b"\xe4\xc3\xa9", b"\xfc")

# the probe has variables of its own, the page leaves the answer in the document
COLLECT = ("<script>addEventListener('load',function(){setTimeout(function(){document.documentElement.dataset.answer=JSON.stringify("
           "{now:r,late:Object.fromEntries(Object.entries(late).map(function(e){return[e[0],e[1]()]}))})},300)})</script>")
PROBE = "document.documentElement.dataset.answer"


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *arguments):
        pass

    def do_GET(self):
        name = self.path[1:].split(".")[0]
        kind = "text/javascript"
        if name in ("classic", "module"):
            kind = "text/html; charset=utf-8"
            extra = " type=module" if name == "module" else ""
            body = ("<!doctype html><title>text</title><body>" + "".join(
                f"<script src=/{n}.js{extra}></script>" for n in [*SCRIPTS, "old"]) + COLLECT + "</body>").encode()
        elif name == "old":
            kind, body = "text/javascript; charset=windows-1252", OLD
        elif name in SCRIPTS:
            body = SCRIPTS[name][0]
        else:
            return self.send_error(404)
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def main():
    binary = str(Path(sys.argv[1]).resolve())
    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server, tempfile.TemporaryDirectory() as directory:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        probe = Path(directory) / "probe.js"
        probe.write_text(PROBE)
        for page in ("classic", "module"):
            result = subprocess.run(
                [binary, str(ROOT / "app/fonts"), str(ROOT / "app/ca-bundle.crt"),
                 f"http://127.0.0.1:{server.server_address[1]}/{page}", str(Path(directory) / "page.png"), "320", "400"],
                capture_output=True, text=True, timeout=30,
                env=dict(os.environ, YOZORA_RENDER_SETTLE_MS="1500", YOZORA_RENDER_SCRIPT=str(probe)))
            found = re.search(r"^yozora-render: script result (\{.*)$", result.stderr, re.MULTILINE)
            assert result.returncode == 0 and found, result.stderr[-2000:]
            data = json.loads(found.group(1))
            wanted = {n: (now, late) for n, (_, now, late) in SCRIPTS.items()}
            wanted["old"] = ("äÃ©", "ü") if page == "classic" else ("\ufffdé", "\ufffd")
            for name, (now, late) in wanted.items():
                assert data["now"].get(name) == now, (page, name, data["now"].get(name), now)
                assert data["late"].get(name) == late, (page, name, data["late"].get(name), late)
        server.shutdown()
    print(f"core script text: {len(wanted)} scripts read right as classic scripts and as modules")


if __name__ == "__main__":
    main()
