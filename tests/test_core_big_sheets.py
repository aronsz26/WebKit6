"""a big style sheet is read in parts: the rules have to be the same as in one piece"""
from http.server import ThreadingHTTPServer
from pathlib import Path
import sys
import threading

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_core_layout_cost as base

PAGE = r"""<!doctype html>
<meta name=viewport content="width=device-width">
<title>sheets</title>
<body><div id=z class=last></div>
<script>
const piece = String.raw`.a#::before{content:"} \" { '"}
.b#{background:url( data:x,"}{'/* ) no-repeat;color:red}
.c#{background:url(data:x,%7B}{/*\)x);color:red}
.d#{background:URL("a)}{b.png");color:red}
.e#{width:1url(3);color:red}
/* } " ' { url( */
@import "nothing.css";
@namespace p "http://x/";
@media (min-width:1px){.f#{color:red}@supports (display:grid){.g#{color:blue}}}
@font-face{font-family:h#;src:url(h.woff)}
@keyframes i#{from{left:0}to{left:1px}}
} .j#{color:red}
) ] .k#{color:red}
.l#[title="]}"]:not(.q){color:red}
.m#{content:"abc
;color:red}
.n\}#{color:red}
@layer o#{.o{color:red}}
@layer p#;
.q#{--v:{a:b};--w:url( 'x)y' );--x:[}]}
.r#{&:hover{color:red} .s{left:1px}}
.t#{(});color:red}
.u#{color:green}
.v#{content:"\41
}.w#{color:red}";color:red}
.x#\/y{width:calc(1px);height:min(\31 px,2px)}
`;
const text = (from, to) => {
    let all = '';
    for (let i = from; i < to; ++i)
        all += piece.replaceAll('#', String(i).padStart(4, '0'));
    return all;
};
const rules = css => {
    const sheet = document.createElement('style');
    sheet.textContent = css;
    document.head.append(sheet);
    const found = Array.from(sheet.sheet.cssRules, rule => rule.cssText);
    sheet.remove();
    return found;
};
try {
    const first = '@charset "utf-8";\n@layer z;\n@import "/first.css";\n@namespace svg "http://www.w3.org/2000/svg";\n';
    const one = rules(text(7, 8)), failed = [];
    const expected = [];
    for (let i = 0; i < 900; ++i)
        expected.push(...one.map(rule => rule.replaceAll('0007', String(i).padStart(4, '0'))));
    const head = rules(first);
    for (const start of ['', '/*\u6f22*/']) {
        const css = first + start + text(0, 900) + '.last{height:37px}\n.open{color:red';
        const got = rules(css);
        const wanted = [...head, ...expected, '.last { height: 37px; }', '.open { color: red; }'];
        if (got.length !== wanted.length)
            failed.push([got.length, wanted.length]);
        for (let i = 0; i < wanted.length && failed.length < 4; ++i) {
            if (got[i] !== wanted[i])
                failed.push([i, got[i], wanted[i]]);
        }
        // a sheet that waits for its import does not count yet
        const sheet = document.createElement('style');
        sheet.textContent = css.slice(first.length);
        document.head.append(sheet);
        if (document.getElementById('z').offsetHeight !== 37)
            failed.push('the last rule does not count');
        sheet.remove();
        document.body.dataset.size = css.length;
    }
    // looks like the end of a rule and is none, right where a part would end
    const fill = count => '\n}' + ('.f{content:"' + 'x'.repeat(1000) + '"}\n').repeat(count);
    for (const odd of ['.a{--x:\\.url(x")}.b{content:" )}.c{color:red}', '.a{--x:\\75\r\nrl(x")}.b{content:" )}.c{color:red}',
        '.a{--x:\\75rl(x")}.b{content:" )}.c{color:red}', '.a{--x:\\75 rl(x")}.b{content:" )}.c{color:red}',
        '<!--url(x")}.b{content:" ){color:red}', '.a{--x:url(x")}.b{content:" )}.c{color:red}', '.a{content:"\\41\n}.b{color:red}"}', '.a{--x:"}"}.b{color:red}']) {
        const one = rules(odd + fill(2));
        for (let before = 0; before < odd.length; ++before) {
            const all = rules('/*' + ' '.repeat(128 * 1024 - 4 - before) + '*/' + odd + fill(150));
            const wanted = one.length + 148 * +one.at(-1).startsWith('.f');
            if (all.length !== wanted || one.some((rule, i) => rule !== all[i] && !rule.includes('.f')))
                failed.push([odd, before, all.length, wanted]);
        }
    }
    document.body.dataset.result = JSON.stringify({size: +document.body.dataset.size, rules: one.length, head: head.length, failed});
} catch (error) {
    document.body.dataset.result = JSON.stringify({error: String(error)});
}
</script>"""

base.PAGES = {
    "/": ("text/html; charset=utf-8", PAGE.encode()),
    "/first.css": ("text/css", b""),
}


def main():
    binary = str(Path(sys.argv[1]).resolve())
    with ThreadingHTTPServer(("127.0.0.1", 0), base.Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            data = base.visit(binary, f"http://127.0.0.1:{server.server_address[1]}/",
                              ";document.body.dataset.result", 3000)
        finally:
            server.shutdown()
    assert data["size"] > 512 * 1024, data
    assert data["rules"] >= 15 and data["head"] == 3, data
    assert not data["failed"], data["failed"]
    print(f"core big sheets: {data['rules'] * 900} rules in {data['size'] // 1024} KB are the same in parts")


if __name__ == "__main__":
    main()
