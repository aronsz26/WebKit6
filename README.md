# WebKit6

A current WebKit inside the real Safari of iOS 6, for the iPhone 4S and iPhone 5.

Safari on iOS 6 still runs Apple's engine from 2012. Many sites refuse to connect, the others fall apart. WebKit6 swaps the engine under Safari for WebKit 2.54.3 (the 2026 WebKitGTK release). Everything around the page is still Apple's Safari: the bars, tabs, bookmarks, history and search. There is no extra browser app and no server in between, pages load and run on the phone itself.

**Before**, stock Safari on an iPhone 4S (Wikipedia, GitHub, MDN):

![stock Safari: two sites cannot connect, GitHub has no layout](docs/ios6/before.png)

**After**, same phone, same Safari, same pages:

![Safari with WebKit6: all three pages load and look right](docs/ios6/after.png)

## What works

- Modern HTTPS, CSS and JavaScript in Safari
- Tabs, back and forward, bookmarks, history, sharing, find on page, restoring tabs after a restart
- Private Browsing keeps cookies and site data apart from the rest and forgets them when you leave it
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

Diagnostics are on by default. The switch in Settings > WebKit6 turns them off.

- **Share Diagnostics** sends about once a day: a random number, the iPhone model, the iOS and WebKit6 version, free space, whether the engine runs, how often Safari crashed and how often iOS ended it
- **Send Report to Developer** only sends when you tap it. It adds what you wrote, up to three crash reports of Safari from the last 30 days, when iOS ended Safari, an error of the engine at the start, your WebKit6 switches and the list of installed packages. Web addresses, mail addresses and the device key Apple puts into crash reports are looked for and taken out first. Your own text goes as you wrote it
- Websites you visit, history, cookies and what you type into websites are never sent
- The number is made up on your iPhone and is not the UDID or serial number. Removing WebKit6 deletes it
- Everything is deleted after 90 days. IP addresses are not stored

## Compatibility

- iPhone 4S on iOS 6.1.3, Safari tested with 1.1 beta 6
- iPhone 5 on iOS 6.1.4, tested with 1.1 beta 6
- Jailbreak with MobileSubstrate and PreferenceLoader
- About 120 MB on the iPhone, keep 250 MB free for the installation
- Other iOS 6 devices are untested. The iPhone 3GS is not supported, it is too slow

## Known limitations

- Apps that reach deep into Apple's web view may not work with the new engine, leave those off. Pages an app brings along itself keep Apple's WebKit, and so does Cydia
- A Wi-Fi login page with a broken certificate is shown by Apple's engine
- Some pages still stay blank or show placeholders. When the memory runs out while a page tries its large scripts, Safari goes back and asks you
- Some sites need more memory than the iPhone 4S has, TikTok and Roblox for example
- Tabs in the background may load again when you return to them, mostly on the 4S
- A YouTube video needs about 20 seconds to start on the 4S. After about a minute YouTube holds it back, it stands for up to half a minute and then goes on. YouTube players inside other sites are too much for these phones, you see a picture of the video there and a tap opens it on YouTube
- Google refuses to sign you in: "This browser or app may not be secure"
- "Clear Cookies and Data" in Apple's Safari settings clears the new engine in Safari the next time you open it. Other apps and websites on the home screen keep their own data
- After a fast scroll the page can stay white for a moment
- Not tested yet: signing in inside other apps, a real hotspot login, file uploads, chats behind a sign-in, long everyday use

## Installation

1.1 is a beta and only on the releases page, marked as pre-release. The stable version is 1.0.1, it changes Safari only and has none of the settings for other apps.

Get the `.deb` from the [releases](https://github.com/aronsz26/WebKit6/releases) and install it with iFile, or over ssh with `dpkg -i`. Then close Safari, Settings and the apps you turned it on for in the app switcher and open them again. No respring needed. An update goes on top of the old version, your settings and data stay.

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
