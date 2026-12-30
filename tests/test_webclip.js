'use strict';

const assert = require('assert');
const fs = require('fs');
const vm = require('vm');

const source = fs.readFileSync('apps/W6WebClip.m', 'utf8');
const literal = source.split('static const char script[] = ')[1].split('char *text =')[0];
const script = literal.match(/"(?:[^"\\]|\\.)*"/g).map(word => JSON.parse(word)).join('');

function facts(meta, links) {
    const document = { getElementsByTagName: tag => tag === 'meta' ? meta : links };
    return JSON.parse(vm.runInNewContext(script, { document, matchMedia: media => ({ matches: media === 'portrait' }) }));
}

function tag(name, content) {
    return { name, content, hasAttribute: key => key === 'content' && content !== undefined };
}

function link(rel, href, media) {
    return { rel, href, media, hasAttribute: key => key === 'href' && href !== undefined, getAttribute: () => '57x57' };
}

const icon = 'apple-touch-icon';
const start = 'apple-touch-startup-image';
const page = facts([tag('Title'), tag('TITLE', 'first'), tag('title', 'second'), tag('__proto__', 'value')], [
    link(icon, 'file:///local'),
    link(icon, 'data:image/png;base64,AA=='),
    link(icon + '-other', 'https://example.org/other'),
    link('shortcut\tAPPLE-TOUCH-ICON-PRECOMPOSED', 'https://example.org/icon'),
    link(start, 'https://example.org/old'),
    link(start, 'https://example.org/new', 'portrait'),
    link(start, 'https://example.org/wide', 'landscape')
]);
assert.strictEqual(page.meta.title, 'first');
assert.strictEqual(page.meta.__proto__, 'value');
assert.deepStrictEqual(page.icons, [{ href: 'https://example.org/icon', sizes: '57x57', precomposed: true }]);
assert.deepStrictEqual(page.starts, [{ href: 'https://example.org/new' }]);
const many = facts([tag('large', 'x'.repeat(1025))], Array.from({ length: 200 }, (_, i) => link(icon, 'https://example.org/' + i)));
assert.deepStrictEqual(many.meta, {});
assert.strictEqual(many.icons.length, 8);
assert.deepStrictEqual(facts([], []), { meta: {}, icons: [], starts: [] });
