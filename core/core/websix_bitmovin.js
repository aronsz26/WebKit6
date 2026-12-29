// stands in for bitmovinplayer.js, two megabytes that bring their own media source player. the phone plays hls and mp4 itself, so a video
// element with the controls of the browser does what the page asks its player for. advertisements and the drawn controls are left out
(function () {
    if (window.bitmovin && window.bitmovin.player) return;
    // whatever else a page wants of the player or of its controls: takes every call, every name and every new
    var any = new Proxy(function () { }, {
        get: function (target, name) {
            if (name === 'then' || name === 'toJSON') return undefined;
            if (name === Symbol.toPrimitive) return function (kind) { return kind === 'number' ? 0 : ''; };
            if (name === Symbol.iterator) return function () { return [][Symbol.iterator](); };
            if (name === 'length') return 0;
            if (name === 'prototype') return target.prototype;
            return typeof name === 'symbol' ? undefined : any;
        },
        set: function () { return true; },
        has: function () { return true; },
        apply: function () { return any; },
        construct: function () { return any; }
    });
    // PlayerEvent.TimeChanged is 'timechanged', the names of all events are made like this
    var names = function (known) {
        return new Proxy(known, { get: function (target, name) { return typeof name !== 'string' || name in target ? target[name] : name.toLowerCase(); } });
    };
    var exported = {
        PlayerEvent: names({}),
        ViewMode: { Inline: 'inline', Fullscreen: 'fullscreen', PictureInPicture: 'pictureinpicture' },
        PlayerType: { Html5: 'html5', Native: 'native', Unknown: 'unknown' },
        StreamType: { Progressive: 'progressive', Dash: 'dash', Hls: 'hls', Smooth: 'smooth', Unknown: 'unknown' }
    };
    var address = function (entry) {
        if (Array.isArray(entry)) {
            // the largest picture that a phone of 480 lines gains from
            var fitting = entry.filter(function (one) { return one && one.url && (!one.height || one.height <= 720); });
            fitting.sort(function (a, b) { return (b.height || 0) - (a.height || 0); });
            entry = fitting[0] || entry[0];
        }
        return !entry ? '' : typeof entry === 'string' ? entry : entry.url || '';
    };
    var passed = { play: 'play', playing: 'playing', pause: 'paused', ended: 'playbackfinished', timeupdate: 'timechanged', seeking: 'seek', seeked: 'seeked', waiting: 'stallstarted' };

    function Player(container, config) {
        if (typeof container === 'string') container = document.getElementById(container);
        config = config || {};
        var playback = config.playback || {}, heard = {}, source = null, stream = 'unknown', wanted = false, stalled = false, gone = false, asked = false, self;
        var video = document.createElement('video');
        video.controls = true;
        video.preload = 'metadata';
        video.setAttribute('playsinline', '');
        video.setAttribute('webkit-playsinline', '');
        video.style.cssText = 'display:block;width:100%;height:auto;aspect-ratio:16/9;background:#000';
        video.muted = !!playback.muted;
        if (typeof playback.volume === 'number') video.volume = Math.max(0, Math.min(1, playback.volume / 100));
        if (config.poster) video.poster = config.poster;
        if (container) container.appendChild(video);

        var tell = function (type, more) {
            var event = { type: type, timestamp: Date.now() };
            for (var key in more) event[key] = more[key];
            (heard[type] || []).slice().forEach(function (listener) {
                try { listener.call(self, event); } catch (error) { console.error(error); }
            });
        };
        var on = function (types, listener) {
            if (typeof listener !== 'function') return;
            [].concat(types).forEach(function (type) { (heard[type] = heard[type] || []).push(listener); });
        };
        var start = function () {
            wanted = true;
            if (!source) return Promise.resolve();
            // without a touch only a silent video may start. the page is not told, its controls wait for the touch
            asked = true;
            var begun = video.play();
            return begun ? begun['catch'](function () { asked = false; }) : Promise.resolve();
        };
        // muted so that it may start by itself. a person who starts it wants to hear it
        video.addEventListener('play', function () {
            if (!asked && playback.muted && !gone) { playback = Object.assign({}, playback, { muted: false }); video.muted = false; }
            asked = false;
        });
        Object.keys(passed).forEach(function (name) {
            video.addEventListener(name, function () {
                if (gone || !source) return;
                if (name === 'waiting') stalled = true;
                tell(passed[name], { time: video.currentTime, issuer: 'api' });
            });
        });
        video.addEventListener('canplay', function () { if (stalled && !gone) { stalled = false; tell('stallended'); } });
        video.addEventListener('volumechange', function () {
            if (gone) return;
            tell(video.muted ? 'muted' : 'unmuted', { issuer: 'api' });
            tell('volumechanged', { targetVolume: video.volume * 100 });
        });
        video.addEventListener('error', function () {
            if (!gone && source) tell('error', { code: 1400, name: 'SOURCE_ERROR', message: 'the video could not be played', data: {} });
        });
        ['webkitbeginfullscreen', 'webkitendfullscreen'].forEach(function (name) {
            video.addEventListener(name, function () { tell('viewmodechanged', { to: self.getViewMode() }); });
        });

        var api = {
            exports: exported,
            version: '8.0.0',
            ads: { isLinearAdActive: function () { return false; }, getActiveAd: function () { return null; }, getActiveAdBreak: function () { return null; }, list: function () { return []; }, schedule: function () { return Promise.resolve([]); }, skip: function () { }, discardAdBreak: function () { } },
            on: on,
            off: function (types, listener) {
                [].concat(types).forEach(function (type) { heard[type] = (heard[type] || []).filter(function (one) { return one !== listener; }); });
            },
            load: function (next) {
                next = next || {};
                var hls = address(next.hls), file = address(next.progressive), url = hls || file;
                if (!url) {
                    tell('error', { code: 1113, name: 'SOURCE_NO_SUPPORTED_TECHNOLOGY', message: 'no stream that the phone plays', data: {} });
                    return Promise.reject(new Error('no stream that the phone plays'));
                }
                source = next;
                stream = hls ? 'hls' : 'progressive';
                stalled = false;
                var poster = next.poster || config.poster;
                if (poster) video.poster = poster;
                if (next.title) video.title = next.title;
                video.src = url;
                if (next.options && next.options.startTime > 0) {
                    video.addEventListener('loadedmetadata', function begin() { video.removeEventListener('loadedmetadata', begin); video.currentTime = next.options.startTime; });
                }
                return new Promise(function (resolve) {
                    setTimeout(function () {
                        resolve();
                        if (gone || source !== next) return;
                        tell('sourceloaded', { source: next });
                        // a page may pause in here, as a list of videos does between two of them
                        var began = wanted || !!playback.autoplay;
                        wanted = began;
                        tell('ready');
                        if (began && wanted) start();
                    }, 0);
                });
            },
            unload: function () {
                source = null;
                wanted = false;
                video.removeAttribute('src');
                video.load();
                tell('sourceunloaded');
                return Promise.resolve();
            },
            destroy: function () {
                gone = true;
                source = null;
                video.removeAttribute('src');
                video.load();
                video.remove();
                return Promise.resolve();
            },
            play: start,
            pause: function () { wanted = false; video.pause(); },
            seek: function (time) { video.currentTime = time; return true; },
            timeShift: function () { },
            getTimeShift: function () { return 0; },
            getMaxTimeShift: function () { return 0; },
            getCurrentTime: function () { return video.currentTime; },
            getDuration: function () { return video.duration || 0; },
            getVideoBufferLength: function () { return video.buffered.length ? Math.max(0, video.buffered.end(video.buffered.length - 1) - video.currentTime) : 0; },
            getAudioBufferLength: function () { return self.getVideoBufferLength(); },
            isPlaying: function () { return !!source && !video.paused && !video.ended; },
            isPaused: function () { return !!source && video.paused; },
            hasEnded: function () { return video.ended; },
            isStalled: function () { return stalled; },
            isLive: function () { return video.duration === Infinity; },
            isMuted: function () { return video.muted; },
            mute: function () { video.muted = true; },
            unmute: function () { video.muted = false; },
            getVolume: function () { return video.volume * 100; },
            setVolume: function (volume) { video.volume = Math.max(0, Math.min(1, volume / 100)); },
            getPlaybackSpeed: function () { return video.playbackRate; },
            setPlaybackSpeed: function (speed) { video.playbackRate = speed; },
            getSource: function () { return source; },
            getConfig: function () { return config; },
            getContainer: function () { return container; },
            getVideoElement: function () { return video; },
            getPlayerType: function () { return 'native'; },
            getStreamType: function () { return stream; },
            setPosterImage: function (url) { video.poster = url; },
            isAirplayAvailable: function () { return false; },
            isAirplayActive: function () { return false; },
            isCastAvailable: function () { return false; },
            isCasting: function () { return false; },
            isDRMSupported: function () { return Promise.reject(new Error('not supported')); },
            isViewModeAvailable: function (mode) { return mode !== 'pictureinpicture'; },
            getViewMode: function () { return video.webkitDisplayingFullscreen ? 'fullscreen' : 'inline'; },
            setViewMode: function (mode) {
                try { if (mode === 'fullscreen') video.webkitEnterFullscreen(); else if (video.webkitDisplayingFullscreen) video.webkitExitFullscreen(); } catch (error) { }
            }
        };
        self = new Proxy(api, { get: function (target, name) { return name === 'then' || typeof name === 'symbol' || name in target ? target[name] : any; } });
        for (var type in config.events) on(type.toLowerCase(), config.events[type]);
        return self;
    }
    Player.version = '8.0.0';
    Player.addModule = function () { };
    Player.getModules = function () { return []; };

    var root = window.bitmovin = window.bitmovin || {};
    root.player = { Player: Player, version: '8.0.0' };
    for (var name in exported) root.player[name] = exported[name];
    // the drawn controls may still arrive, they do not get along with this player
    Object.defineProperty(root, 'playerui', { get: function () { return any; }, set: function () { }, configurable: true, enumerable: true });
})();
