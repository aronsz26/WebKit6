// reader mode: the article of the page as a document of its own. it runs after yozora_readability.js in the isolated world of the page, __yzParams is
// {theme: "light" | "dark" | "black", accent: "#rrggbb", fontPercent: 70 to 250}. the value is the html of the page, "" when the page holds no article
(function () {
    var params = __yzParams;
    var article = null;
    try {
        // Readability takes the document apart, it works on a copy
        var copy = document.cloneNode(true);
        // folded chapters that the find of the page may open are part of the text (the mobile wikipedia), only what is truly hidden is not
        Array.prototype.forEach.call(copy.querySelectorAll('[hidden="until-found"]'), function (chapter) {
            chapter.removeAttribute('hidden');
        });
        // some sites cut the text into boxes of one kind to put advertisements between, and only one of them would win
        Array.prototype.forEach.call(copy.querySelectorAll('article'), function (whole) {
            var first = {};
            Array.prototype.forEach.call(whole.querySelectorAll('div[class],section[class]'), function (box) {
                var kind = box.className, texts = 0;
                if (/comment/i.test(kind) || box.closest('article') !== whole)
                    return;
                for (var child = box.firstElementChild; child; child = child.nextElementSibling)
                    texts += child.tagName === 'P' && child.textContent.trim().length > 60;
                if (first[kind] && texts && !first[kind].contains(box)) {
                    while (box.firstChild)
                        first[kind].appendChild(box.firstChild);
                } else if (!first[kind] && texts > 1)
                    first[kind] = box;
            });
        });
        article = new Readability(copy).parse();
    } catch (e) {
        return '';
    }
    if (!article || !article.content || String(article.textContent || '').replace(/\s+/g, ' ').trim().length < 200)
        return '';

    function escapeHtml(text) {
        return String(text).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');
    }

    var palettes = {
        light: { background: '#fbfaff', text: '#1d1b20', subtle: '#625f6a', line: '#e0dde8', code: '#efedf4' },
        dark: { background: '#141218', text: '#e6e0e9', subtle: '#a9a4b2', line: '#35323b', code: '#211f26' },
        black: { background: '#000000', text: '#e6e0e9', subtle: '#a9a4b2', line: '#2a2830', code: '#16141a' }
    };
    var colors = palettes[params.theme] || palettes.light;
    var accent = /^#[0-9a-fA-F]{6}$/.test(params.accent) ? params.accent : '#6750a4';
    var size = Math.max(70, Math.min(250, (params.fontPercent | 0) || 100));

    var plain = String(article.textContent || '');
    var cjk = /[぀-ヿ㐀-鿿가-힯]/.test(plain.slice(0, 600));
    var minutes = Math.max(1, Math.round(cjk ? plain.replace(/\s+/g, '').length / 450 : plain.split(/\s+/).length / 220));

    var title = article.title || document.title || location.hostname;
    var parts = [];
    if (article.siteName)
        parts.push(escapeHtml(article.siteName));
    if (article.byline)
        parts.push(escapeHtml(String(article.byline).replace(/\s+/g, ' ').trim()));
    parts.push(minutes + ' min');

    var css = 'html{-webkit-text-size-adjust:none}'
        + 'body{margin:0;background:' + colors.background + ';color:' + colors.text + ';font:' + size + '%/1.65 -apple-system,Roboto,"Helvetica Neue",Arial,sans-serif;word-wrap:break-word}'
        + 'article{max-width:42em;margin:0 auto;padding:22px 20px 64px}'
        + '.meta{color:' + colors.subtle + ';font-size:.82em;margin:0 0 .6em}'
        + 'h1{font-size:1.65em;line-height:1.25;margin:.1em 0 .7em}'
        + 'h2,h3,h4{line-height:1.3;margin:1.4em 0 .5em}'
        + 'p,ul,ol,blockquote,figure,pre,table{margin:0 0 1.1em}'
        + 'a{color:' + accent + '}'
        + 'img,video,svg,iframe{max-width:100%;height:auto}'
        + 'figure{margin-left:0;margin-right:0}'
        + 'figcaption{color:' + colors.subtle + ';font-size:.85em}'
        + 'blockquote{margin-left:0;padding-left:1em;border-left:3px solid ' + colors.line + ';color:' + colors.subtle + '}'
        + 'pre,code{background:' + colors.code + ';border-radius:6px;font-family:Menlo,Courier,monospace;font-size:.88em}'
        + 'pre{padding:.8em;overflow:auto}code{padding:.1em .3em}pre code{padding:0;background:none}'
        + 'table{display:block;overflow:auto;border-collapse:collapse}td,th{border:1px solid ' + colors.line + ';padding:.3em .5em}'
        + 'hr{border:0;border-top:1px solid ' + colors.line + '}'
        + '.source{margin-top:2em;padding-top:1em;border-top:1px solid ' + colors.line + ';color:' + colors.subtle + ';font-size:.82em}';

    var direction = article.dir === 'rtl' ? ' dir="rtl"' : '';
    var language = article.lang ? ' lang="' + escapeHtml(article.lang) + '"' : '';
    return '<!DOCTYPE html>\n<html' + language + direction + '><head><meta charset="utf-8">'
        + '<meta name="viewport" content="width=device-width, initial-scale=1">'
        + '<title>' + escapeHtml(title) + '</title><style>' + css + '</style></head><body><article>'
        + '<div class="meta">' + parts.join(' · ') + '</div><h1>' + escapeHtml(title) + '</h1>'
        + article.content
        + '<p class="source"><a href="' + escapeHtml(location.href) + '">' + escapeHtml(location.hostname) + '</a></p>'
        + '</article></body></html>';
})();
