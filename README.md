# WebKit6

A current WebKit inside the real Safari of iOS 6, for the iPhone 4S and iPhone 5.

Safari on iOS 6 still runs Apple's engine from 2012, and most of today's websites fall apart in it or do not open at all. WebKit6 swaps the engine under Safari for WebKit 2.54.3 (the 2026 WebKitGTK release). Everything around the page is still Apple's Safari: the bars, tabs, bookmarks, history and search. There is no extra browser app and no server in between, pages load and run on the phone itself.

**Before**, Safari with Apple's engine on an iPhone 5 (apple.com, GitHub, YouTube, Google):

![Apple's engine: apple.com and GitHub without their layout, YouTube says the browser is outdated, Google in its simplest form](docs/ios6/before.png)

**After**, same phone, same Safari, same pages:

![WebKit6: all four pages look right, a YouTube video plays and Google says that the iPhone 5 has no modern WebKit](docs/ios6/after.png)

## What works

- Modern HTTPS, CSS and JavaScript in Safari
- Tabs, back and forward, bookmarks, history, sharing, find on page, restoring tabs after a restart
- Private Browsing keeps cookies and site data apart from the rest and forgets them when you leave it
- Safari Reader on articles
- YouTube: search, playing, seeking and full screen
- Sign-in pages of GitHub, Microsoft, Facebook and others open, and the checks of Cloudflare, hCaptcha and reCAPTCHA show up
- Pop-ups, `alert()` and `confirm()`, select lists, long press menus, PDF and MP4 files
- Wi-Fi login pages, and websites on the home screen with their own icon and start picture
- Web pages inside other apps, for every app you switch on. Tried with the Google app, Amazon, Burger King, Wikipedia and a few more
- Smooth scrolling. The page is drawn on its own thread, so it keeps moving while scripts run

## Settings

**Settings > WebKit6**

- **New Engine**: turn it off to get Apple's engine back. Applies the next time Safari starts.
- **Wi-Fi Login** and **Home Screen Websites**: on by default.
- **All Apps**: off by default, turns the engine on in the apps you installed that show websites, Apple's own apps and Cydia stay as they are. **Choose Apps** sets a single one and goes before All Apps. Close the app in the app switcher first.
- **Large Scripts**: off by default. Very big JavaScript files are skipped because they make these phones slow and eat their memory. YouTube, sign-in pages, chats and captchas may always load them. A page that stays blank without them is tried again with them, in Private Browsing you are asked first. You can allow them for one more site with the share button in Safari.
- **Send Report to Developer**: write what went wrong, send it and get a number for your report
- **Share Diagnostics**: on by default, see below

If Safari or another app does not get through its start three times in a row, it goes back to Apple's engine by itself and tells you.

## Diagnostics

**Share Diagnostics is on by default.** If you update from 1.1 beta 6 without a saved answer, sharing turns on. If you chose No, it stays off. To turn it off, go to **Settings > WebKit6 > Share Diagnostics**.

About once a day, WebKit6 sends a random installation ID, phone model, iOS and WebKit6 versions, free disk space, engine status and seven-day counts of Safari crashes and likely unexpected exits. Automatic diagnostics exclude browsing history, cookies and page contents.

**Send Report to Developer…** works even with diagnostics off. Tap Send to share the same data plus selected settings, installed package names and versions, any engine startup error, up to three Safari crash reports and records of unexpected exits from the last 30 days. WebKit6 tries to remove web and email addresses and some IDs from error text. Your optional message is sent unfiltered, up to 2,000 characters. Leave out personal details.

Removing WebKit6 deletes the installation ID from the phone.

## Tested with 1,000 websites

1,000 well-known websites were opened one after the other on both phones, scrolled and tapped by a program, with development builds of 1.1. It checks whether a site shows its content, not whether everything on it works, and it never signs in.

| | iPhone 5 | iPhone 4S |
|---|---|---|
| shows its content | 932 | 920 |
| shows it on the second try or with its large scripts | 12 | 21 |
| asks for a robot check or refuses access | 29 | 27 |
| Safari closed | 3 | 4 |
| first text or picture, half of the sites are faster | 2.1 s | 2.7 s |
| scrolling | 60 fps | 60 fps |

All results: [docs/websites.md](docs/websites.md)

## Compatibility

- iPhone 5 on iOS 6.1.4 and iPhone 4S on iOS 6.1.3, both tested
- iPads on iOS 6: it installs, but it is **not tested on any iPad yet** and there may be bugs. Proper iPad support is planned for 1.2
- iPhone 4: not supported yet, planned for 1.2. The iPhone 3GS, iPod touch 4 and first iPad are not supported, they are too slow or have too little memory
- Jailbreak with MobileSubstrate and PreferenceLoader
- About 120 MB on the iPhone, keep 250 MB free for the installation

## Known limitations

- Double tap to zoom is missing, use two fingers. Planned for 1.2
- Large pages can use up the memory, then iOS closes Safari. This is rare but happens more on the 4S, mostly after a long time with many sites
- On the 4S some menus and buttons do nothing because their script was too large and left out. **Allow Large Scripts** in the share menu brings them back
- Some pages still stay blank or show placeholders. When the memory runs out while a page tries its large scripts, Safari goes back and asks you
- Some sites need more memory than the iPhone 4S has, TikTok and Roblox for example
- Tabs in the background may load again when you return to them, mostly on the 4S
- Simple pages load faster with Apple's engine, and it needs less memory. [Measurements](docs/websites.md)
- A YouTube video needs about 20 seconds to start on the 4S. After about a minute YouTube holds it back, it stands for up to half a minute and then goes on. YouTube players inside other sites are too much for these phones, you see a picture of the video there and a tap opens it on YouTube
- Google refuses to sign you in: "This browser or app may not be secure"
- Apps that reach deep into Apple's web view may not work with the new engine, leave those off. Pages an app brings along itself keep Apple's WebKit, and so does Cydia
- A Wi-Fi login page with a broken certificate is shown by Apple's engine
- "Clear Cookies and Data" in Apple's Safari settings clears the new engine in Safari the next time you open it. Other apps and websites on the home screen keep their own data
- After a fast scroll the page can stay white for a moment
- No AVIF pictures
- Not tested yet: signing in inside other apps, a real hotspot login, file uploads, chats behind a sign-in

## Installation

In Cydia add the source `http://cydia.classicproject.app/` and install **WebKit6**. Or take the `.deb` from the [releases](https://github.com/aronsz26/WebKit6/releases) and install it with iFile, or over ssh with `dpkg -i`.

Then close Safari, Settings and the apps you turned it on for in the app switcher and open them again. No respring needed. An update goes on top of 1.0.1 or a beta, your settings and data stay.

Removing the package in Cydia deletes the cookies and data of the new engine, and Safari is the stock one again after you closed it once. Bookmarks and history stay.

## How it works

iOS 6 apps talk to WebKit through an old interface that current WebKit no longer has, so the system copy cannot be replaced. Safari itself is split cleanly, though: one class loads pages, one is a tab, one is the interface. A small Substrate loader opens the new engine in Safari, hooks these classes, puts its own page view where Apple's web view was and keeps the tab's back and forward list in sync. Safari does the rest as it always did. In other apps the engine takes the place of the page inside a `UIWebView`, and the app hears the same calls as before.

To make it usable on an A5 and A6 chip:

- scrolling moves finished tiles instead of drawing the page again, and the page gets less time while a finger is down
- a page that keeps itself busy while nobody touches it gets its timers bundled
- tiles live in IOSurfaces, so nothing is copied on the way to the screen
- the code is built for armv7 with the JavaScript JIT, and mimalloc replaces the system allocator
- script size and run time have limits per device (`core/yozora_budget.c`)

The Safari part is in `safari/`, the one for other apps in `apps/`, the engine in `core/`.

## Building

You need a Mac, an iOS 6.1 SDK, clang from LLVM, `ldid`, python 3.12, cmake, ninja, make, pkg-config, git, Perl with JSON::PP, Ruby, and a Linux machine with [Theos](https://theos.dev), rsync and dpkg-deb that you can reach over ssh. Theos' older linker does the last step, because Apple's current one cannot link this much armv7 code.

```bash
cp scripts/ios6/env.example.sh env.sh      # fill in the paths
. ./env.sh
python3 -B scripts/fetch_core.py
python3 -B scripts/build_core_tools.py
for s in core text web; do python3 -B scripts/fetch_${s}_deps.py; done
python3 -B scripts/fetch_darwin_sources.py
python3 -B scripts/fetch_network_sources.py
bash scripts/build_core_deps.sh
python3 -B scripts/build_web_deps.py ios
bash scripts/build_text_deps.sh ios
bash scripts/build_webcore_ios.sh graphics
ninja -C "$YOZORA_WEBCORE_IOS_BUILD/armv7" YozoraCore WebCore JavaScriptCore WTF bmalloc PAL Skia mimalloc-obj
python3 scripts/ios6/build_safari.py
scripts/ios6/build_deb.sh
```

The package ends up in `$WEBKIT6_ROOT/out/`. Emoji are Google's Noto Color Emoji, because Apple's pictures may not be passed on.

To use a changed WebKit or another changed library, build that library again and repeat the last two lines, they link and pack everything.

## AI disclosure

The code WebKit6 adds to Yozora was written mostly with Claude Code, under my direction and tested on my own devices.

## Credits and license

WebKit6 is a modified version of [Yozora](https://github.com/sqmrak/yozora) by sqmrak and contributors, who ported WebKit to old iOS. Without that work this would not exist. Changed in December 2026: built into Safari instead of a browser of its own, faster scrolling, script limits, page history and font fixes. Yozora's own readme is in [docs/yozora.md](docs/yozora.md).

Yozora is copyright its authors. The changes and additions of WebKit6 are copyright © 2026 aronsz26.

Yozora and the code WebKit6 adds are free software under the GNU General Public License version 3, see [LICENSE](LICENSE). If you pass on a changed version, keep these notices, say what you changed and publish your source under the same license.

The license covers the code, not the name WebKit6 or its icon as a sign of where a build comes from (GPL section 7, c and e). Give a changed version another name and icon, so nobody takes it for this one.

WebKit and the bundled libraries and fonts keep their own licenses, see [NOTICE](NOTICE). The package has their full texts in `/var/lib/webkit6/THIRD-PARTY-NOTICES.txt`. WebKit is a trademark of Apple Inc. Not affiliated with Apple.
