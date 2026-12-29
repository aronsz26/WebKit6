#!/usr/bin/env python3
"""the small player that stands in for bitmovinplayer.js, with a page made like newsmax.com. needs node"""
import os, subprocess, sys
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
page = r"""
const fs = require('fs'), assert = require('assert');
class Video {
    constructor() { this.style = {}; this.heard = {}; this.attributes = {}; this.paused = true; this.ended = false; this.muted = false; this.volume = 1; this.currentTime = 0; this.duration = NaN; this.buffered = { length: 0 }; this.plays = 0; }
    setAttribute(n, v) { this.attributes[n] = v; }
    removeAttribute(n) { delete this[n]; }
    addEventListener(t, f) { (this.heard[t] = this.heard[t] || []).push(f); }
    removeEventListener(t, f) { this.heard[t] = this.heard[t].filter(x => x !== f); }
    fire(t) { (this.heard[t] || []).slice().forEach(f => f.call(this)); }
    play() { ++this.plays; if (this.refuse) return Promise.reject(new Error('NotAllowedError')); this.paused = false; this.fire('play'); this.fire('playing'); return Promise.resolve(); }
    pause() { if (!this.paused) { this.paused = true; this.fire('pause'); } }
    load() { } remove() { this.removed = true; }
}
const made = [], box = { appendChild(v) { this.child = v; } };
global.window = global;
global.document = { createElement: () => { const v = new Video; made.push(v); return v; }, getElementById: () => box };
eval(fs.readFileSync(process.argv[1], 'utf8'));
const tick = () => new Promise(r => setTimeout(r, 5));
(async () => {
    const log = [], config = { ui: false, poster: 'p.jpg', playback: { autoplay: true, muted: true }, events: { ready: () => log.push('ready'), playbackfinished: () => log.push('finished') } };
    const player = new bitmovin.player.Player(box, config), video = box.child;
    for (const name of ['Error', 'Warning', 'AdError', 'AdStarted']) player.on(player.exports.PlayerEvent[name], () => log.push(name));
    player.on(player.exports.PlayerEvent.Paused, () => log.push('paused'));
    // before the list has come
    player.pause(); await player.play();
    assert.equal(video.plays, 0);
    player.load({ title: 't', poster: 'q.jpg', hls: 'https://x/a.m3u8' }).then(() => log.push('loaded'));
    assert.equal(video.src, 'https://x/a.m3u8'); assert.equal(video.poster, 'q.jpg'); assert.equal(video.muted, true); assert.equal(video.controls, true);
    await tick();
    assert.deepEqual(log, ['ready', 'loaded']); assert.equal(video.plays, 1); assert.equal(player.isPlaying(), true);
    // started by the page it stays silent, a touch on the controls brings the sound
    assert.equal(video.muted, true); video.pause(); log.pop(); await video.play(); assert.equal(video.muted, false);
    // the controls of the page: every class, call and name goes through
    const ui = bitmovin.playerui, layouts = ui.UIFactory.defaultLayouts;
    ui.SubtitleOverlay.prototype.isCea608FormattingEnabled = () => false;
    assert.equal(typeof ui.CaptionToggleButton, 'function');
    layouts.smallScreen() instanceof ui.UIContainer;
    const manager = new ui.UIManager(player, [{ ui: () => layouts.main({}), condition: c => c.isAd }], {});
    manager.getSubtitleSettingsManager().fontColor.value = 'white';
    ui.PlaybackTimeLabelMode.RemainingTime; new ui.AdControlBar({ components: [new ui.Container({})] });
    for (const x of ui) assert.fail(); assert.equal(`${ui.X}`, ''); assert.equal(await ui.X, ui.X);
    bitmovin.playerui = { real: true }; assert.notEqual(bitmovin.playerui.real, true);
    // the next one of a list, whose ready handler pauses: it waits for play()
    video.ended = true; video.paused = true; video.fire('ended'); assert.equal(log.pop(), 'finished'); video.ended = false;
    player.on('ready', () => player.pause());
    const plays = video.plays;
    await player.load({ progressive: [{ url: 'big.mp4', height: 1080 }, { url: 'fits.mp4', height: 720 }, { url: 'low.mp4', height: 360 }] });
    assert.equal(video.src, 'fits.mp4'); await tick(); assert.equal(video.plays, plays); await player.play(); assert.equal(video.plays, plays + 1);
    // a start that needs a touch is no error of the page
    video.refuse = true; await player.play();
    await assert.rejects(player.load({ dash: 'a.mpd' })); assert.equal(log.includes('Error'), true);
    player.mute(); assert.equal(player.isMuted(), true); player.setVolume(50); assert.equal(player.getVolume(), 50);
    player.subtitles.list().length; player.someNewCall({}).more; assert.equal(await Promise.resolve(player), player);
    await player.destroy(); assert.equal(video.removed, true);
    console.log('bitmovin ok');
})().catch(e => { console.error(e); process.exit(1); });
"""
r = subprocess.run(["node", "-e", page, os.path.join(root, "core/core/websix_bitmovin.js")], capture_output=True, text=True, timeout=30)
print(r.stdout + r.stderr, end="")
sys.exit(r.returncode or "bitmovin ok" not in r.stdout)
