"""parts of a blob that are kept on their own have to come back as one"""
from http.server import ThreadingHTTPServer
from pathlib import Path
import sys
import threading

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_core_layout_cost as base

PAGE = r"""<!doctype html>
<title>blobs</title>
<body>
<script>
(async () => {
    const failed = [];
    const text = 'a\u00e4\u6f22\u{1f600}\n'.repeat(120000), plain = 'x'.repeat(700000);
    const bytes = new Uint8Array(600000).map((_, i) => i * 7);
    const cases = {
        text: [text], mixed: ['1', text, '2', bytes, '3', bytes.buffer, plain, '4'],
        small: ['a', new Uint8Array([98, 99]), 'd', ''], empty: [''], none: [],
        nested: [new Blob([text, '5']), plain, new Blob([bytes])],
    };
    const encoder = new TextEncoder;
    for (const [name, parts] of Object.entries(cases)) {
        const flat = [];
        const add = part => {
            if (part instanceof Blob)
                (part.size > 700000 ? [text, '5'] : [bytes]).forEach(add);
            else
                flat.push(typeof part == 'string' ? encoder.encode(part) : new Uint8Array(part.buffer || part));
        };
        parts.forEach(add);
        const wanted = new Uint8Array(flat.reduce((sum, part) => sum + part.length, 0));
        flat.reduce((at, part) => (wanted.set(part, at), at + part.length), 0);
        const blob = new Blob(parts), got = new Uint8Array(await blob.arrayBuffer());
        if (blob.size !== wanted.length || got.length !== wanted.length || got.some((byte, i) => byte !== wanted[i]))
            failed.push([name, blob.size, got.length, wanted.length]);
        const middle = new Uint8Array(await blob.slice(500000, 700010).arrayBuffer());
        if (middle.some((byte, i) => byte !== wanted[500000 + i]))
            failed.push([name, 'slice']);
    }
    for (const body of [text, new Blob(cases.mixed)]) {
        const answer = await fetch('/count', {method: 'POST', body});
        const sent = typeof body == 'string' ? encoder.encode(body) : new Uint8Array(await body.arrayBuffer());
        const wanted = sent.length + ' ' + sent.reduce((sum, byte) => sum + byte, 0), got = await answer.text();
        if (got !== wanted)
            failed.push(['upload', got, wanted]);
    }
    document.body.dataset.result = JSON.stringify({count: Object.keys(cases).length, failed});
})().catch(error => document.body.dataset.result = JSON.stringify({error: String(error)}));
</script>"""

base.PAGES = {"/": ("text/html; charset=utf-8", PAGE.encode())}


class Handler(base.Handler):
    def do_POST(self):
        length = int(self.headers["Content-Length"])
        body = f"{length} {sum(self.rfile.read(length))}".encode()
        self.send_response(200)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def main():
    binary = str(Path(sys.argv[1]).resolve())
    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            data = base.visit(binary, f"http://127.0.0.1:{server.server_address[1]}/",
                              ";document.body.dataset.result", 5000)
        finally:
            server.shutdown()
    assert not data["failed"], data["failed"]
    print(f"core big blobs: {data['count']} blobs and 2 uploads are whole")


if __name__ == "__main__":
    main()
