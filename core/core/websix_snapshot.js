// save a page whole: the document as one html text that shows without the network. it runs in the isolated world of the page, __yzParams is
// {budget: bytes}, window.__yzTools has cached(url) (a data: address of a resource the page loaded, from the memory cache of the core, or null) and
// cachedText(url) (the text of a style sheet, or null). pictures, style sheets and what they pull in (fonts, backgrounds, @import) are put inside
// while the budget lasts, the rest keeps its address on the net. scripts, frames and plug-ins are left out
(function () {
    var tools = window.__yzTools;
    var budget = Math.max(0, __yzParams.budget | 0);
    var used = 0;
    var base = document.baseURI;

    function absolute(url, relativeTo) {
        try {
            return new URL(url, relativeTo || base).href;
        } catch (e) {
            return null;
        }
    }

    // a resource as a data: address, null when the page did not load it, it is over the budget, or it is not an http address
    function inline(url) {
        if (!url)
            return null;
        if (/^data:/i.test(url))
            return url;
        if (!/^https?:/i.test(url) || used >= budget)
            return null;
        var data = tools.cached(url);
        if (data === null || data === undefined || used + data.length > budget)
            return null;
        used += data.length;
        return data;
    }

    function rulesText(sheet) {
        var text = '';
        try {
            var rules = sheet.cssRules;
            for (var i = 0; i < rules.length; i++)
                text += rules[i].cssText + '\n';
        } catch (e) {
            return null;
        }
        return text;
    }

    function rewriteCss(css, sheetUrl, depth) {
        css = css.replace(/@import\s+(?:url\(\s*)?(["']?)([^"')\s;]+)\1\s*\)?([^;]*);/gi, function (whole, quote, address, media) {
            var url = absolute(address, sheetUrl);
            media = media.trim();
            var text = url && depth < 3 ? tools.cachedText(url) : null;
            if (text === null || text === undefined || used + text.length > budget)
                return url ? '@import url("' + url + '")' + (media ? ' ' + media : '') + ';' : '';
            used += text.length;
            var inner = rewriteCss(text, url, depth + 1);
            return media ? '@media ' + media + '{' + inner + '}' : inner;
        });
        return css.replace(/url\(\s*(["']?)([^"')]+)\1\s*\)/gi, function (whole, quote, address) {
            address = address.trim();
            if (/^(data:|#|about:)/i.test(address))
                return whole;
            var url = absolute(address, sheetUrl);
            var data = inline(url);
            return 'url("' + (data !== null ? data : (url || address)) + '")';
        });
    }

    var root = document.documentElement.cloneNode(true);

    // the same elements of the document and of its copy, in the same order
    function pairs(selector) {
        var original = document.documentElement.querySelectorAll(selector);
        var copy = root.querySelectorAll(selector);
        var count = Math.min(original.length, copy.length);
        var result = [];
        for (var i = 0; i < count; i++)
            result.push([original[i], copy[i]]);
        return result;
    }

    // all of them are taken before anything is removed from the copy, so a removed element cannot shift the pairs
    var imagePairs = pairs('img');
    var videoPairs = pairs('video');
    var sheetPairs = pairs('link[rel~="stylesheet"], style');
    var linkPairs = pairs('a[href], area[href]');
    var formPairs = pairs('form[action]');

    imagePairs.forEach(function (pair) {
        var source = pair[0].currentSrc || pair[0].src;
        var data = inline(source);
        var image = pair[1];
        image.removeAttribute('srcset');
        image.removeAttribute('sizes');
        image.removeAttribute('loading');
        if (data !== null)
            image.setAttribute('src', data);
        else if (source)
            image.setAttribute('src', source);
    });
    var sources = root.querySelectorAll('picture source');
    for (var s = 0; s < sources.length; s++)
        sources[s].parentNode.removeChild(sources[s]);

    videoPairs.forEach(function (pair) {
        var poster = pair[0].poster;
        var video = pair[1];
        video.removeAttribute('src');
        if (poster) {
            var data = inline(poster);
            video.setAttribute('poster', data !== null ? data : poster);
        }
    });
    var tracks = root.querySelectorAll('video source, audio source, audio, track');
    for (var t = 0; t < tracks.length; t++) {
        if (tracks[t].parentNode)
            tracks[t].parentNode.removeChild(tracks[t]);
    }

    sheetPairs.forEach(function (pair) {
        var original = pair[0];
        var copy = pair[1];
        var rel = (original.getAttribute('rel') || '').toLowerCase();
        if (original.tagName === 'LINK') {
            if (/\balternate\b/.test(rel))
                return;
            var href = original.href;
            var text = href ? tools.cachedText(href) : null;
            if (text === null || text === undefined)
                text = original.sheet ? rulesText(original.sheet) : null;
            if (text === null || used + text.length > budget) {
                if (href)
                    copy.setAttribute('href', href);
                return;
            }
            used += text.length;
            var style = document.createElement('style');
            var media = copy.getAttribute('media');
            if (media)
                style.setAttribute('media', media);
            style.textContent = rewriteCss(text, href, 0);
            copy.parentNode.replaceChild(style, copy);
        } else {
            // a style element that a script filled through the object model has no text, its rules are in the sheet
            var own = copy.textContent;
            if (!own.trim() && original.sheet) {
                var rules = rulesText(original.sheet);
                if (rules)
                    own = rules;
            }
            copy.textContent = rewriteCss(own, base, 0);
        }
    });

    // sheets that a script made and put on the document
    var adopted = document.adoptedStyleSheets || [];
    var head = root.querySelector('head');
    for (var a = 0; a < adopted.length && head; a++) {
        var adoptedText = rulesText(adopted[a]);
        if (adoptedText) {
            var adoptedStyle = document.createElement('style');
            adoptedStyle.textContent = rewriteCss(adoptedText, base, 0);
            head.appendChild(adoptedStyle);
        }
    }

    var drop = root.querySelectorAll('script, noscript, iframe, frame, frameset, object, embed, applet, base, meta[http-equiv], '
        + 'link[rel~="preload"], link[rel~="prefetch"], link[rel~="modulepreload"], link[rel~="dns-prefetch"], link[rel~="preconnect"], '
        + 'link[rel~="manifest"], link[rel~="icon"], link[rel~="shortcut"], link[rel~="apple-touch-icon"], link[rel~="alternate"]');
    for (var d = 0; d < drop.length; d++) {
        if (drop[d].parentNode)
            drop[d].parentNode.removeChild(drop[d]);
    }

    linkPairs.forEach(function (pair) {
        var link = pair[1];
        var address = pair[0].getAttribute('href');
        if (/^\s*javascript:/i.test(address))
            link.setAttribute('href', '#');
        else if (!/^#/.test(address))
            link.setAttribute('href', pair[0].href);
    });
    formPairs.forEach(function (pair) {
        pair[1].setAttribute('action', pair[0].action);
    });

    var all = root.querySelectorAll('*');
    for (var e = 0; e < all.length; e++) {
        var element = all[e];
        var names = element.getAttributeNames ? element.getAttributeNames() : [];
        for (var n = 0; n < names.length; n++) {
            if (/^on/i.test(names[n]) || names[n] === 'nonce' || names[n] === 'integrity')
                element.removeAttribute(names[n]);
        }
        var inlineStyle = element.getAttribute('style');
        if (inlineStyle && /url\(/i.test(inlineStyle))
            element.setAttribute('style', rewriteCss(inlineStyle, base, 0));
    }

    if (head) {
        var charset = document.createElement('meta');
        charset.setAttribute('charset', 'utf-8');
        var origin = document.createElement('base');
        origin.setAttribute('href', base);
        head.insertBefore(origin, head.firstChild);
        head.insertBefore(charset, head.firstChild);
    }
    return '<!DOCTYPE html>\n' + root.outerHTML;
})();
