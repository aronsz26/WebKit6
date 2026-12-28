#!/bin/bash
# packs out/safari into out/*.deb. dpkg-deb runs on the linux box, gzip because the dpkg of ios 6 knows nothing newer
set -euo pipefail
P="$(cd "$(dirname "$0")/../../packaging/ios6" && pwd)"; O="$WEBKIT6_ROOT/out"; export COPYFILE_DISABLE=1
[ -f "$O/safari/webkit6/WebKit6Safari.dylib" ] || { echo "run scripts/ios6/build_safari.py first"; exit 1; }
[ ! -e "$O/safari/webkit6/data" ] || { echo "a profile must not go into a package"; exit 1; }
[ ! -e "$O/safari/webkit6/fonts/AppleColorEmoji.ttf" ] || { echo "apple's emoji font must not go into a package"; exit 1; }
V=$(sed -n 's/^Version: //p' "$P/control"); T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/DEBIAN" "$T/var/lib" "$T/Library/MobileSubstrate" "$T/Library/PreferenceLoader" "$T/Library/LaunchDaemons"
cp "$P"/* "$T/DEBIAN/"; cp -R "$O/safari/webkit6" "$T/var/lib/"
python3 -B "$P/../../scripts/ios6/notices.py" > "$T/var/lib/webkit6/THIRD-PARTY-NOTICES.txt"
cp -R "$O/safari/DynamicLibraries" "$T/Library/MobileSubstrate/"; cp -R "$O/safari/Preferences" "$T/Library/PreferenceLoader/"; cp -R "$O/safari/PreferenceBundles" "$T/Library/"
cp "$O/safari/relay/webkit6-relay" "$O/safari/relay/webkit6-report" "$T/var/lib/webkit6/"; cp "$O/safari/relay/"*.plist "$T/Library/LaunchDaemons/"
find "$T" -name .DS_Store -delete; find "$T" -type d -exec chmod 755 {} +; find "$T" -type f -exec chmod 644 {} +
chmod 755 "$T"/DEBIAN/p* "$T/var/lib/webkit6/webkit6-relay" "$T/var/lib/webkit6/webkit6-report" "$T/var/lib/webkit6/WebKit6Safari.dylib" "$T/Library/MobileSubstrate/DynamicLibraries/WebKit6Safari.dylib" "$T/Library/PreferenceBundles/WebKit6Prefs.bundle/WebKit6Prefs"
echo "Installed-Size: $(du -sk "$T" | cut -f1)" >> "$T/DEBIAN/control"
F="com.aronsz26.webkit6_${V}_iphoneos-arm.deb"
# under another name until it is whole, a run that broke off once left half a package behind
part="$O/.part.deb"; trap 'rm -rf "$T" "$part"' EXIT
tar -C "$T" --no-xattrs -czf - . | ssh "$WEBKIT6_LD_HOST" 'set -e; d=$(mktemp -d); trap "rm -rf $d" EXIT; mkdir $d/p; tar xzf - -C $d/p; dpkg-deb --root-owner-group -Zgzip -z9 --uniform-compression -b $d/p $d/o.deb >&2; dpkg-deb -c $d/o.deb > /dev/null; cat $d/o.deb' > "$part"
[ -s "$part" ] || { echo "the package is empty"; exit 1; }
mv -f "$part" "$O/$F"
echo "$O/$F"
