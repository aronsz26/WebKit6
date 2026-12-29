from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parent.parent
ran = []
asked = []
PAD = "function f%d(a){return a*%d}\n"


def script(name, kilobytes):
    text, n = f"new Image().src='/ran/{name}';\n", 0
    while len(text) < kilobytes * 1024:
        text += PAD % (n, n)
        n += 1
    return text


LARGE = "<!doctype html><body><p>text</p><script src=/large.js></script></body>"
PAGES = {
    "/": "<!doctype html><body><script src=/small.js></script><script src=/large.js></script><script src=/chunked.js></script>"
         "<script>" + script("inline-small", 4) + "</script><script>" + script("inline-large", 300) + "</script>"
         "<script type=module src=/module.js></script><p>text</p></body>",
    # five scripts under the limit for one script, together over the limit for a page
    "/many": "<!doctype html><body>" + "".join(f"<script src=/part{n}.js></script>" for n in range(6)) + "<p>text</p></body>",
    # what lazy loading scripts leave behind, and a picture that is there already
    "/pictures": "<!doctype html><body><script src=/large.js></script><img src='data:image/gif;base64,R0lGODlhAQABAAAAACw=' data-src=/ran/data width=50 height=50>"
                 "<div><img src=/ran/there data-src=/ran/wrong width=50 height=50></div><div><noscript><img src=/ran/noscript width=50 height=50></noscript></div>"
                 "<noscript><img src=/ran/counter width=1 height=1></noscript><x-img src=/ran/custom.jpg width=50 height=50></x-img>"
                 "<picture><source data-srcset=/ran/picture><img width=50 height=50></picture></body>",
    # a page that hides itself from browsers without scripts and sends them on, as google does, and one that only hides itself
    "/hidden": "<!doctype html><body><script src=/large.js></script><noscript><style>.other{color:red}</style><meta http-equiv=refresh content='0;url=/ran/sent-on'></noscript>"
               "<noscript><style>table,div,span,p{display:none}</style></noscript><div><img src='data:image/gif;base64,R0lGODlhAQABAAAAACw=' data-src=/ran/shown width=50 height=50></div></body>",
    # asks for a script it does not get again and again
    "/again": "<!doctype html><body><script>var n=0;(function ask(){var s=document.createElement('script');s.src='/large.js';"
              "s.onerror=function(){if(++n<5)setTimeout(ask,20);else new Image().src='/ran/five'};document.head.appendChild(s)})()</script></body>",
    # hold the page still for a dialog: one whose script never comes, one that is there. asks for the large script when it has loaded
    "/held": "<!doctype html><style>.held body{position:fixed;overflow:hidden}</style><body><p style='height:3000px'>text</p>" + "%s",
    "/dialog": "<!doctype html><style>.held body{overflow:hidden}</style><body><p style='height:3000px'>text</p><div style='position:fixed;inset:20px;background:#fff'>dialog</div>" + "%s",
    # nothing but the question about cookies: its script is over the limit and comes from a host that only asks such questions
    "/consent/": "<!doctype html><body><p>text</p><script src='http://cmp.localhost:%d/large.js'></script><script src=/module.js></script></body>",
    # pages that are nothing without their scripts are let have them by their path, one with a word like it in a longer name is not
    "/login": LARGE, "/account/sign-in.html": LARGE, "/iad/myprofile/chat": LARGE, "/news/login-trouble": LARGE, "/chatter": LARGE,
    # moves on to its chat without loading anew and asks for the script again
    "/moves": "<!doctype html><body><p>text</p><script>var s=document.createElement('script');s.src='/large.js';s.onerror=function(){new Image().src='/ran/refused';"
              "history.pushState({},'','/messages/7');var t=document.createElement('script');t.src='/large.js';document.head.appendChild(t)};document.head.appendChild(s)</script></body>",
    "/loop": "<!doctype html><body><p>text</p><script>new Image().src='/ran/loop-start';setTimeout(()=>{new Image().src='/ran/after-loop'},0);for(;;);</script></body>",
}
HOLD = ("<script>onload=function(){setTimeout(function(){document.documentElement.className='held';var s=document.createElement('script');s.src='/large.js';document.head.appendChild(s);"
        "setTimeout(function(){scrollTo(0,500);new Image().src='/ran/'+(getComputedStyle(document.body).overflowY)},5500)},100)}</script></body>")
for name in ("/held", "/dialog"):
    PAGES[name] %= HOLD
SCRIPTS = {"/small.js": script("small", 20), "/large.js": script("large", 400), "/chunked.js": script("chunked", 400), "/module.js": script("module", 400)}
SCRIPTS.update({f"/part{n}.js": script(f"part{n}", 140) for n in range(6)})


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.0"

    def log_message(self, *arguments):
        pass

    def do_GET(self):
        if self.path.startswith("/ran/"):
            ran.append(self.path[5:])
        elif self.path == "/large.js":
            asked.append(self.path)
        if self.path.startswith("/ran/there"):
            # a picture that loads, two points wide
            body = bytes.fromhex("47494638396102000200800000000000ffffff2c00000000020002000002028451003b")
            self.send_response(200)
            self.send_header("Content-Type", "image/gif")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        text = PAGES.get(self.path) or SCRIPTS.get(self.path)
        self.send_response(200 if text else 404)
        self.send_header("Content-Type", "text/html" if self.path in PAGES else "text/javascript")
        body = (text or "").encode()
        # without a length the size is only known while it arrives
        if self.path != "/chunked.js":
            self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def visit(binary, url, memory, allow=None, wait=1500, actions=None):
    ran.clear()
    with tempfile.TemporaryDirectory(prefix="websix-limits-") as directory:
        environment = dict(os.environ, WEBSIX_DEVICE_MEMORY_MB=str(memory), WEBSIX_RENDER_WAIT_MS=str(wait))
        if actions:
            environment["WEBSIX_RENDER_ACTIONS"] = actions
        if allow:
            (Path(directory) / "script-sites.txt").write_text(allow)
            environment["WEBSIX_RENDER_SITE_DATA"] = directory
        started = time.monotonic()
        result = subprocess.run([binary, str(ROOT / "app/fonts"), str(ROOT / "app/ca-bundle.crt"), url, str(Path(directory) / "page.png"), "320", "400"],
                                capture_output=True, text=True, timeout=60, env=environment)
        assert result.returncode == 0, result
        return set(ran), time.monotonic() - started


def main():
    binary = str(Path(sys.argv[1]).resolve())
    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    url = f"http://127.0.0.1:{server.server_address[1]}/"
    small = {"small", "inline-small"}
    assert visit(binary, url, 503)[0] == small, ran
    everything = small | {"large", "chunked", "inline-large", "module"}
    assert visit(binary, url, 503, "websix-script-sites 1\n127.0.0.1\tgranted\n")[0] == everything, ran
    parts = visit(binary, url + "many", 503)[0]
    # four of 140 KB fit into the 600 KB of a page, which four depends on what the network brings first
    assert len(parts) == 4, parts
    assert visit(binary, url + "many", 1015)[0] == {f"part{n}" for n in range(6)}, ran
    found = visit(binary, url + "pictures", 503)[0]
    assert found == {"data", "there", "noscript", "custom.jpg", "picture"}, found
    asked.clear()
    assert visit(binary, url + "again", 503)[0] == {"five"} and len(asked) == 1, (ran, asked)
    # what a page does to browsers without scripts is not done to it here
    found = visit(binary, url + "hidden", 503)[0]
    assert found == {"shown"}, found
    # a page that is held for a dialog that never comes scrolls again, one with its dialog stays held
    found = visit(binary, url + "held", 503, wait=7000)[0]
    assert found == {"visible"}, found
    found = visit(binary, url + "dialog", 503, wait=7000)[0]
    assert found == {"hidden"}, found
    port = server.server_address[1]
    PAGES["/consent/"] %= port
    found = visit(binary, url + "consent/", 503)[0]
    assert found == {"large"}, found
    for path in ("login", "account/sign-in.html", "iad/myprofile/chat"):
        assert visit(binary, url + path, 503)[0] == {"large"}, (path, ran)
    for path in ("news/login-trouble", "chatter"):
        assert visit(binary, url + path, 503)[0] == set(), (path, ran)
    # the person has the last word
    assert visit(binary, url + "login", 503, "websix-script-sites 1\n127.0.0.1\tdenied\n")[0] == set(), ran
    # what is chosen in a private session counts there and only there, whatever the normal one keeps
    page, host = url + "chatter", "127.0.0.1"
    visit(binary, page, 503, "websix-script-sites 1\n127.0.0.1\tgranted\n", actions=f"private:1;large:0:{host};tab:{page}")
    assert ran.count("large") == 1, ran
    visit(binary, page, 503, "websix-script-sites 1\n127.0.0.1\tgranted\n", actions=f"private:1;large:0:{host};private:forget;private:0;tab:{page}")
    assert ran.count("large") == 2, ran
    visit(binary, page, 503, "websix-script-sites 1\n127.0.0.1\tdenied\n", actions=f"private:1;large:1:{host};tab:{page}")
    assert ran.count("large") == 1, ran
    found = visit(binary, url + "moves", 503)[0]
    assert found == {"refused", "large"}, found
    # with the scripts of the site allowed the page is left alone
    found = visit(binary, url + "pictures", 503, "websix-script-sites 1\n127.0.0.1\tgranted\n")[0]
    assert found == {"large", "there"}, found
    # the endless script is ended and the page goes on
    loop, seconds = visit(binary, url + "loop", 503)
    assert "after-loop" in loop, (loop, seconds)
    print(f"core script limits: large scripts left out, small ones and allowed sites run, an endless script ended after {seconds:.0f} s in all")


if __name__ == "__main__":
    main()
