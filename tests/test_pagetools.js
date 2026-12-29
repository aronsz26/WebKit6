// runs the reader and the snapshot scripts of core/core (Readability, websix_reader.js, websix_snapshot.js) against a real DOM. the natives of the core
// are stood in for by a table. needs jsdom: npm install jsdom in a directory of its own, then NODE_PATH=that/node_modules node tests/test_pagetools.js
const fs = require('fs');
const path = require('path');
const assert = require('assert');
let JSDOM;
try {
  ({ JSDOM } = require('jsdom'));
} catch (error) {
  console.log('skipped: jsdom is not installed');
  process.exit(0);
}
const root = path.join(__dirname, '..', 'core', 'core') + path.sep;
const readability = fs.readFileSync(root + 'websix_readability.js', 'utf8');
const reader = fs.readFileSync(root + 'websix_reader.js', 'utf8');
const snapshot = fs.readFileSync(root + 'websix_snapshot.js', 'utf8');

const paragraph = 'The quick brown fox jumps over the lazy dog while the committee reads the long report about browsers and fonts. ';
const body = Array.from({ length: 12 }, () => '<p>' + paragraph + 'More text, with a <a href="/more">relative link</a> and an <b>emphasis</b>.</p>').join('\n');
const html = `<!DOCTYPE html><html lang="en"><head><title>Site | A Fine Article</title><meta charset="utf-8">
<link rel="stylesheet" href="/style.css"><link rel="stylesheet" href="https://cdn.example.net/other.css"><link rel="icon" href="/f.ico">
<style>.hero{background:url(/hero.png)}</style><script>window.bad = 1;</script></head>
<body onload="evil()"><nav><a href="/">Home</a><a href="/about">About</a><a href="javascript:void(0)">Menu</a></nav>
<div class="sidebar"><ul><li><a href="/x">x</a></li><li><a href="/y">y</a></li></ul></div>
<article><h1>A Fine Article</h1><p class="byline">By Jane Writer</p>
<img src="/photo.jpg" srcset="/photo.jpg 1x, /photo2.jpg 2x" alt="a photo">
${body}</article><footer>Copyright</footer><iframe src="https://ads.example.net/"></iframe>
<noscript><p>Please enable scripts</p></noscript><div class="hero" style="background-image:url('/inline.png')">hero</div></body></html>`;

function windowOf(url) {
  const dom = new JSDOM(html, { url, runScripts: 'outside-only', pretendToBeVisual: true });
  return dom.window;
}

// ---- reader
{
  const window = windowOf('https://example.org/news/a-fine-article');
  window.__yzParams = { theme: 'dark', accent: '#6750a4', fontPercent: 120 };
  const result = window.eval(readability + '\n' + reader);
  assert.strictEqual(typeof result, 'string', 'reader returned ' + typeof result);
  assert.ok(result.startsWith('<!DOCTYPE html>'), result.slice(0, 80));
  assert.ok(result.includes('<h1>A Fine Article</h1>') || result.includes('A Fine Article'), 'title');
  assert.ok(result.includes('The quick brown fox'), 'body text');
  assert.ok(result.includes('background:#141218'), 'dark palette');
  assert.ok(result.includes('font:120%'), 'font size');
  assert.ok(/href="https:\/\/example\.org\/more"/.test(result), 'relative links made absolute');
  assert.ok(!result.includes('Please enable scripts') && !result.includes('Copyright') && !result.includes('class="sidebar"'), 'page furniture left out');
  assert.ok(result.includes('By Jane Writer') || result.includes('Jane Writer'), 'byline');
  assert.ok(/<p class="source"><a href="https:\/\/example\.org\/news\/a-fine-article">example\.org<\/a><\/p>/.test(result), 'source line');
  // a page without an article gives ""
  const empty = new JSDOM('<html><head><title>x</title></head><body><p>short</p></body></html>', { url: 'https://example.org/', runScripts: 'outside-only' }).window;
  empty.__yzParams = { theme: 'light', accent: '#6750a4', fontPercent: 100 };
  assert.strictEqual(empty.eval(readability + '\n' + reader), '');
  // the document was not changed by the extraction
  assert.ok(window.document.querySelector('nav'), 'document untouched');
  console.log('reader ok');
}

// ---- snapshot
{
  const window = windowOf('https://example.org/news/a-fine-article');
  const cached = {
    'https://example.org/photo.jpg': 'data:image/jpeg;base64,AAAA',
    'https://example.org/hero.png': 'data:image/png;base64,BBBB',
    'https://example.org/inline.png': 'data:image/png;base64,CCCC',
    'https://example.org/font.woff2': 'data:font/woff2;base64,DDDD',
  };
  const texts = {
    'https://example.org/style.css': 'body{color:#111}@font-face{font-family:F;src:url("font.woff2") format("woff2")}.a{background:url(missing.png)}',
  };
  const asked = [];
  window.__yzTools = {
    cached: (url) => { asked.push(url); return Object.prototype.hasOwnProperty.call(cached, url) ? cached[url] : null; },
    cachedText: (url) => (Object.prototype.hasOwnProperty.call(texts, url) ? texts[url] : null),
  };
  // jsdom gives the image the currentSrc a browser would
  const image = window.document.querySelector('img');
  Object.defineProperty(image, 'currentSrc', { value: 'https://example.org/photo.jpg' });
  window.__yzParams = { budget: 1000000 };
  const out = window.eval(snapshot);
  assert.strictEqual(typeof out, 'string');
  assert.ok(out.startsWith('<!DOCTYPE html>\n<html'), out.slice(0, 60));
  assert.ok(!/<script/i.test(out) && !/<iframe/i.test(out) && !/<noscript/i.test(out), 'scripts, frames and noscript left out');
  assert.ok(!/onload=/i.test(out), 'event handler attributes left out');
  assert.ok(out.includes('<img') && out.includes('src="data:image/jpeg;base64,AAAA"') && !out.includes('srcset'), 'image inlined');
  assert.ok(out.includes('<style>body{color:#111}') || out.includes('body{color:#111}'), 'cached sheet inlined as style');
  assert.ok(out.includes('url("data:font/woff2;base64,DDDD")'), 'font of the sheet inlined, relative to the sheet');
  assert.ok(out.includes('url("https://example.org/missing.png")'), 'what is not cached keeps its absolute address');
  assert.ok(out.includes('url("data:image/png;base64,BBBB")'), 'background of a style element inlined');
  assert.ok(/style="background-image:\s*url\(&quot;data:image\/png;base64,CCCC&quot;\)|style="background-image:\s*url\("data:image\/png;base64,CCCC"\)/.test(out), 'inline style url inlined: ' + out.match(/style="[^"]*"/));
  assert.ok(out.includes('href="https://cdn.example.net/other.css"'), 'a sheet that is not cached stays a link with an absolute address');
  assert.ok(/<a href="https:\/\/example\.org\/about">/.test(out) && out.includes('href="#"'), 'links absolute, javascript: links neutral');
  assert.ok(!out.includes('f.ico'), 'icon links left out');
  assert.ok(/<base href="https:\/\/example\.org\/news\/a-fine-article">/.test(out) && out.includes('<meta charset="utf-8">'), 'base and charset');
  assert.ok(window.document.querySelector('script') && window.document.querySelector('iframe'), 'the document itself was not changed');
  // the budget: nothing is inlined past it and what is left keeps its address
  const small = windowOf('https://example.org/news/a-fine-article');
  small.__yzTools = { cached: () => 'data:image/jpeg;base64,' + 'A'.repeat(500), cachedText: () => null };
  small.__yzParams = { budget: 600 };
  const limited = small.eval(snapshot);
  const inlined = (limited.match(/data:image\/jpeg/g) || []).length;
  assert.ok(inlined === 1, 'only what fits the budget is inlined, got ' + inlined);
  assert.ok(limited.includes('url("https://example.org/hero.png")'), 'a resource over the budget keeps its address');
  console.log('snapshot ok');
}
