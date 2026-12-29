from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import re
import statistics
import subprocess
import sys
import tempfile
import threading

ROOT = Path(__file__).resolve().parent.parent

PICTURE = b"""<svg xmlns="http://www.w3.org/2000/svg" width="40" height="20">
<rect width="40" height="20" fill="#4488cc"/></svg>"""

CASES = r"""<!doctype html>
<meta name=viewport content="width=device-width">
<title>sizes</title>
<style>img{background:#48c}</style>
<body><div id=z style="width:300px"></div>
<script>
const P = 'data:image/svg+xml,' + encodeURIComponent(
    '<svg xmlns="http://www.w3.org/2000/svg" width="40" height="20">' +
    '<rect width="40" height="20" fill="red"/></svg>');
const I = style => `<img id=i src='${P}' style="${style}">`;
const z = document.getElementById('z');
let failed = [], count = 0;

async function check(name, html, change, expected) {
    z.innerHTML = html;
    const image = document.getElementById('i');
    await image.decode().catch(() => 0);
    document.body.offsetHeight;
    change(document.getElementById('a'));
    document.body.offsetHeight;
    const rect = image.getBoundingClientRect();
    const actual = [Math.round(rect.width), Math.round(rect.height)];
    count++;
    if (actual[0] !== expected[0] || actual[1] !== expected[1])
        failed.push([name, actual, expected]);
}

(async () => {
    await check('fixed',
        `<div id=a style="height:200px"><div style="height:50%">${I('height:100%')}</div></div>`,
        a => a.style.height='100px', [100,50]);
    await check('percent chain',
        `<div id=a style="height:200px"><div style="height:50%"><div style="height:50%">${I('height:100%')}</div></div></div>`,
        a => a.style.height='400px', [200,100]);
    await check('auto',
        `<div id=a><div>${I('height:100%')}</div></div>`,
        a => a.style.paddingTop='9px', [40,20]);
    await check('ratio',
        `<div id=a style="width:200px"><div style="aspect-ratio:2/1">${I('height:100%;width:100%')}</div></div>`,
        a => a.style.width='100px', [100,50]);
    await check('flex row',
        `<div id=a style="display:flex;height:100px"><div style="flex:1">${I('height:100%')}</div></div>`,
        a => a.style.height='60px', [120,60]);
    await check('flex column',
        `<div id=a style="display:flex;flex-direction:column;height:100px"><div style="flex:1;min-height:0">${I('height:100%')}</div></div>`,
        a => a.style.height='70px', [140,70]);
    await check('nested flex',
        `<div id=a style="display:flex;height:100px"><div style="flex:1"><div style="height:100%"><div style="height:50%">${I('height:100%')}</div></div></div></div>`,
        a => a.style.height='80px', [80,40]);
    await check('grid',
        `<div id=a style="display:grid;grid-template-rows:100px"><div>${I('height:100%')}</div></div>`,
        a => a.style.gridTemplateRows='50px', [100,50]);
    await check('direct grid',
        `<div id=a style="display:grid;grid-template-rows:100px;justify-items:start">${I('height:100%')}</div>`,
        a => a.style.gridTemplateRows='30px', [60,30]);
    await check('cell',
        `<table cellpadding=0 cellspacing=0><tr><td id=a style="height:100px">${I('height:100%')}</td></tr></table>`,
        a => a.style.height='60px', [120,60]);
    await check('nested cell',
        `<table cellpadding=0 cellspacing=0><tr><td id=a style="height:100px"><div style="height:100%">${I('height:100%')}</div></td></tr></table>`,
        a => a.style.height='60px', [120,60]);
    await check('absolute',
        `<div id=a style="position:relative;height:100px"><div style="position:absolute;top:0;bottom:0">${I('height:100%')}</div></div>`,
        a => a.style.height='50px', [100,50]);
    await check('float',
        `<div id=a style="height:100px"><div style="float:left;height:100%">${I('height:100%')}</div></div>`,
        a => a.style.height='40px', [80,40]);
    await check('viewport',
        `<div id=a style="height:10vh"><div style="height:100%">${I('height:100%')}</div></div>`,
        a => a.style.height='20px', [40,20]);
    await check('minimum',
        `<div id=a style="height:100px"><div style="height:100%">${I('min-height:50%')}</div></div>`,
        a => a.style.height='160px', [160,80]);
    await check('maximum',
        `<div id=a style="height:100px"><div style="height:100%">${I('height:500px;max-height:50%')}</div></div>`,
        a => a.style.height='60px', [60,30]);
    await check('auto to fixed',
        `<div id=a><div style="height:100%">${I('height:100%')}</div></div>`,
        a => a.style.height='70px', [140,70]);
    await check('fixed to auto',
        `<div id=a style="height:90px"><div style="height:100%">${I('height:100%')}</div></div>`,
        a => a.style.height='auto', [40,20]);
    await check('flex through auto',
        `<div id=a style="display:flex;height:100px"><div><div>${I('height:100%')}</div></div></div>`,
        a => a.style.height='60px', [40,20]);
    await check('flex no stretch',
        `<div id=a style="display:flex;height:100px"><div>${I('height:100%')}</div></div>`,
        a => a.style.alignItems='flex-start', [40,20]);
    await check('nested grid',
        `<div id=a style="display:grid;grid-template-rows:100px"><div><div style="height:50%">${I('height:100%')}</div></div></div>`,
        a => a.style.gridTemplateRows='80px', [80,40]);
    await check('grid through auto',
        `<div id=a style="display:grid;grid-template-rows:100px"><div><div>${I('height:100%')}</div></div></div>`,
        a => a.style.gridTemplateRows='60px', [40,20]);
    await check('nested ratio',
        `<div id=a style="width:200px"><div style="aspect-ratio:2"><div style="height:50%">${I('height:100%')}</div></div></div>`,
        a => a.style.width='160px', [80,40]);
    await check('minimum on auto',
        `<div id=a style="min-height:100px">${I('height:100%')}</div>`,
        a => a.style.minHeight='150px', [40,20]);
    await check('maximum on block',
        `<div id=a style="height:100px;max-height:80px"><div style="height:100%">${I('height:100%')}</div></div>`,
        a => a.style.maxHeight='60px', [120,60]);
    await check('columns',
        `<div id=a style="columns:2;column-gap:0;height:100px;column-fill:auto"><div style="height:50%">${I('display:block;height:100%')}</div></div>`,
        a => a.style.height='80px', [80,40]);
    await check('inline block',
        `<div id=a style="height:100px"><div style="display:inline-block;height:50%">${I('display:block;height:100%')}</div></div>`,
        a => a.style.height='80px', [80,40]);
    await check('auto inline block',
        `<div id=a style="height:100px"><div style="display:inline-block">${I('display:block;height:100%')}</div></div>`,
        a => a.style.height='80px', [40,20]);
    await check('nested calc',
        `<div id=a style="height:100px"><div style="height:calc(100% - 10px)">${I('height:50%')}</div></div>`,
        a => a.style.height='90px', [80,40]);

    z.innerHTML = '';
    z.dataset.result = JSON.stringify({count, failed});
})().catch(error => {
    z.dataset.result = JSON.stringify({error:String(error)});
});
</script>"""

COST = r"""<!doctype html>
<meta name=viewport content="width=device-width">
<title>layout</title>
<style>
body{margin:0;width:300px}
.row{display:flex}
.column{width:100%;min-width:0}
.box{width:60px;aspect-ratio:2/1}
img{display:block;width:100%;height:auto}
.percent img{height:100%}
</style>
<body>
<div><svg id=mark width=20 height=20></svg></div>
<div id=items></div>
<script>
let content = '';
for (let i = 0; i < 60; ++i)
    content += '<div><p>Item ' + i + ' with some text</p>' +
        '<div class=box><img src="/picture.svg"></div></div>';
for (let i = 0; i < 4; ++i)
    content = '<div class=row><div class=column>' + content + '</div></div>';
document.getElementById('items').innerHTML = content;
</script>"""

MEASURE = r"""
;(() => {
    const items = document.getElementById('items');
    const mark = document.getElementById('mark');
    const pictures = Array.from(items.querySelectorAll('img'));
    const samples = {plain:[], percent:[]};
    let step = 0;

    function change() {
        mark.style.width = (21 - (step++ % 2)) + 'px';
        return document.body.offsetHeight;
    }

    function measure(kind) {
        items.className = kind;
        document.body.offsetHeight;
        if (pictures.length !== 60 || pictures.some(image =>
            !image.complete || image.naturalWidth !== 40 ||
            image.offsetWidth !== 60 || image.offsetHeight !== 30))
            throw new Error('unexpected picture size in ' + kind);

        // warm the current layout before timing it
        for (let i = 0; i < 4; ++i)
            change();

        const start = performance.now();
        for (let i = 0; i < 40; ++i)
            change();
        samples[kind].push(performance.now() - start);
    }

    try {
        for (let i = 0; i < 5; ++i) {
            measure(i % 2 ? 'percent' : 'plain');
            measure(i % 2 ? 'plain' : 'percent');
        }
        return JSON.stringify(samples);
    } catch (error) {
        return JSON.stringify({error:String(error)});
    }
})()
"""

PAGES = {
    "/sizes": ("text/html; charset=utf-8", CASES.encode()),
    "/cost": ("text/html; charset=utf-8", COST.encode()),
    "/picture.svg": ("image/svg+xml", PICTURE),
}


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.0"

    def log_message(self, *arguments):
        pass

    def do_GET(self):
        item = PAGES.get(self.path)
        if item is None:
            self.send_error(404)
            return
        kind, body = item
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def visit(binary, url, script, settle):
    with tempfile.TemporaryDirectory(prefix="websix-layout-") as directory:
        probe = Path(directory) / "probe.js"
        probe.write_text(script)
        environment = dict(os.environ,
                           WEBSIX_DEVICE_MEMORY_MB="503",
                           WEBSIX_RENDER_SETTLE_MS=str(settle),
                           WEBSIX_RENDER_WAIT_MS="0",
                           WEBSIX_RENDER_SCRIPT=str(probe))
        result = subprocess.run(
            [binary, str(ROOT / "app/fonts"), str(ROOT / "app/ca-bundle.crt"),
             url, str(Path(directory) / "page.png"), "320", "400"],
            capture_output=True, text=True, timeout=16, env=environment)
        assert result.returncode == 0, result.stderr[-3000:]
        found = re.search(r"^websix-render: script result (.*)$",
                          result.stderr, re.MULTILINE)
        assert found and found.group(1).startswith("{"), result.stderr[-3000:]
        data = json.loads(found.group(1))
        assert "error" not in data, data
        return data


def main():
    binary = str(Path(sys.argv[1]).resolve())
    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_address[1]}"
        try:
            sizes = visit(binary, url + "/sizes",
                          ";document.getElementById('z').dataset.result", 1800)
            assert sizes["count"] == 29, sizes
            assert not sizes["failed"], sizes["failed"]

            samples = visit(binary, url + "/cost", MEASURE, 500)
        finally:
            server.shutdown()

    assert len(samples["plain"]) == len(samples["percent"]) == 5, samples
    plain = statistics.median(samples["plain"])
    percent = statistics.median(samples["percent"])
    assert plain > 0 and percent > 0, samples
    ratio = percent / plain
    assert ratio < 6, (ratio, samples)
    print(f"core layout cost: 29 sizes correct, percent heights {ratio:.2f}x")


if __name__ == "__main__":
    main()
