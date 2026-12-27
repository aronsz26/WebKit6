#!/usr/bin/env python3
"""builds the engine as a library for safari and the other apps: . env.sh && python3 scripts/ios6/build_safari.py  ->  out/safari/
same sources and flags as the app (meow.toml) plus safari/*.m and apps/*.m. linked with ld64 on a linux box, apple's current linker makes no branch islands for more than 16 MB of armv7 code"""
import os, sys, tomllib, subprocess, shutil, shlex, pathlib, concurrent.futures as cf
S = pathlib.Path(__file__).resolve().parents[2]; os.chdir(S)
W = pathlib.Path(os.environ['WEBKIT6_ROOT']).resolve()
T = tomllib.load(open('meow.toml', 'rb'))
TC, SDK, DEPS = os.environ['YOZORA_TC'], os.environ['YOZORA_SDK_V7'], os.environ['YOZORA_CORE_DEPS']
base = [TC+'/clang', '-target', 'armv7-apple-ios5.0', '-mcpu=cortex-a9', '-B', TC, '-mlinker-version=253', '-isysroot', SDK]
exp = lambda a: a.replace('${DEPS}', DEPS).replace('${slice}', 'armv7')
app = T['target']['app-armv7']; objdir = W/'work/safariobj'; objdir.mkdir(exist_ok=True); (S/'build/armv7').mkdir(parents=True, exist_ok=True)
subprocess.run([sys.executable, '-B', 'scripts/export_link_line.py', str(pathlib.Path(os.environ['YOZORA_WEBCORE_IOS_BUILD'])/'armv7'), 'build/armv7/link.rsp'], check=True)
# WEBKIT6_LD_HOST=local links here with an ld64 built from cctools-port (WEBKIT6_LD), nothing travels
class Here:
    def run(self, a, **k):
        if host != 'local': return subprocess.run(a, **k)
        if a[0] == 'ssh': return subprocess.run(['bash', '-c', a[2].replace('cd '+R, 'cd '+shlex.quote(str(W)), 1)], **k)
        src, dst = a[-2], a[-1]
        if dst.startswith(host+':'):
            if '--files-from' in a or src.endswith('/'): return subprocess.CompletedProcess(a, 0)
            return subprocess.run(['cp', src, str(W/dst.split(R+'/', 1)[1])], **k)
        return subprocess.run(['cp', str(W/src.split(R+'/', 1)[1]), dst], **k)
far = Here(); host = os.environ['WEBKIT6_LD_HOST']; R = 'webkit6-link'; LD = os.environ.get('WEBKIT6_LD', '~/theos/toolchain/linux/iphone/bin/ld'); rel = lambda p: os.path.relpath(p, W); out = W/'out/safari'; res = out/'webkit6'; lib = res/'WebKit6Safari.dylib'
# with the word loader only the small loader is built
if 'loader' not in sys.argv:
    files = [f for src in app['src'] for f in src['files'] if not f.endswith('app_main.m')]+['safari/YZSafariEnvironment.m', 'safari/YZSafariPage.m', 'safari/YZSafariHooks.m', 'safari/YZWarm.m', 'apps/YZWebClip.m', 'apps/YZAppsPage.m', 'apps/YZAppsHooks.m']
    hdr = max(p.stat().st_mtime for d in ('app', 'core', 'core/core', 'safari', 'apps') for p in pathlib.Path(d).glob('*.h'))
    def cc(f):
        o = objdir/(f.replace('/', '_')+'.o')
        if o.exists() and o.stat().st_mtime > max(hdr, os.stat(f).st_mtime): return o, 0, ''
        r = subprocess.run(base+[exp(a) for a in app['cflags']]+['-Wno-cast-function-type-mismatch', '-Wno-deprecated-declarations', '-include', 'safari/YZSafariPrefix.h', '-c', f, '-o', str(o)], capture_output=True, text=True)
        return o, r.returncode, r.stderr
    objs, bad = [], False
    with cf.ThreadPoolExecutor(8) as ex:
        for o, rc, err in ex.map(cc, files):
            objs.append(str(o))
            if rc: bad = True; print(err[:4000])
    if bad: sys.exit('compile failed')
    B = pathlib.Path(os.environ['YOZORA_WEBCORE_IOS_BUILD'])/'armv7'; 
    words = [w if not (w.endswith(('.a', '.o')) and not w.startswith('/')) else str(B/w) for w in shlex.split(open('build/armv7/link.rsp').read())]
    dirs = [w[2:] for w in words if w.startswith('-L/')]
    words = [next((d+'/lib'+w[2:]+'.a' for d in dirs if w.startswith('-l') and os.path.exists(d+'/lib'+w[2:]+'.a')), w) for w in words if not w.startswith('-L/')]
    need = objs+[w for w in words if w.startswith('/')]
    listing = W/'work/link-safari.txt'; listing.write_text('\n'.join(sorted({rel(p) for p in need}))+'\n')
    far.run(['rsync', '-aL', '--files-from', str(listing), str(W)+'/', host+':'+R+'/'], check=True)
    stamp = W/'work/link-sdk.stamp'
    if not stamp.exists() or stamp.read_text() != SDK:
        far.run(['rsync', '-a', '--exclude', '*.h', SDK+'/', host+':'+R+'/'+rel(SDK)+'/'], check=True); stamp.write_text(SDK)
    # only the entry points are exported, or dyld merges our weak c++ symbols with those of apple's javascriptcore
    args = ['-dylib', '-install_name', '/private/var/lib/webkit6/WebKit6Safari.dylib', '-exported_symbol', '_webkit6_safari_start', '-exported_symbol', '_webkit6_apps_start',
            '-arch', 'armv7', '-iphoneos_version_min', '5.0', '-sdk_version', '6.1', '-syslibroot', rel(SDK), '-search_paths_first', '-headerpad_max_install_names', '-dead_strip',
            '-map', 'WebKit6Safari.map', '-o', 'WebKit6Safari.dylib']+[rel(o) for o in objs]
    for w in words:
        if w.startswith('-Wl,'): args += w[4:].split(',')
        elif w.startswith('/'): args.append(rel(w))
        else: args.append(w)
    args += ['-framework', 'CoreLocation', '-framework', 'SystemConfiguration', '-framework', 'Security', '-lSystem']
    r = far.run(['ssh', host, 'cd '+R+' && '+LD+' '+shlex.join(args)], capture_output=True, text=True)
    lines = [l for l in r.stderr.splitlines() if 'was built for newer' not in l and 'was built for iOS' not in l]
    print('\n'.join(l[:300] for l in lines[:60]))
    if r.returncode: sys.exit('link failed')
    shutil.rmtree(out, ignore_errors=True); res.mkdir(parents=True)
    # the last build is still here, so only what changed travels
    far.run(['rsync', '-az', host+':'+R+'/WebKit6Safari.dylib', 'build/armv7/WebKit6Safari.unstripped'], check=True)
    subprocess.run(['cp', 'build/armv7/WebKit6Safari.unstripped', str(lib)], check=True)
    subprocess.run([TC+'/strip', '-x', '-S', str(lib)], check=True)
    # asserts carry the build folder, nobody needs to know it. same length, so nothing moves
    here = str(W).encode(); lib.write_bytes(lib.read_bytes().replace(here, b'/build'.ljust(len(here), b'/')))
    subprocess.run([TC+'/ldid', '-S', str(lib)], check=True)
    for key in ('file', 'tree'):
        for e in T['ipa']['ipa-armv7'].get(key, []):
            p, to = pathlib.Path(e['from']), e['to']
            if to in ('Yozora', 'WebKit6', 'Info.plist') or to.startswith(('Default', 'Icon', 'AppIcon', 'LaunchScreen')) or p.name == 'Yozora': continue
            # safari needs no launch images, mascots or start page logos
            if to.startswith(('LaunchImage', 'Fox', 'fox', 'senko', 'yozora', 'yz-logo', 'yz-wordmark', 'zh-Hans')): continue
            (shutil.copytree if p.is_dir() else shutil.copy)(p, res/to) if '/' not in to else ((res/to).parent.mkdir(parents=True, exist_ok=True), shutil.copy(p, res/to) if p.is_file() else shutil.copytree(p, res/to, dirs_exist_ok=True))
    shutil.copy('LICENSE', res/'LICENSE')
    # apple's emoji may not be passed on, NotoColorEmoji.ttf takes their place
    for n in ('fonts/AppleColorEmoji.ttf', 'NOTICE-Emoji.txt'): (res/n).unlink(missing_ok=True)
# the small loader for substrate
sub = out/'DynamicLibraries'; sub.mkdir(exist_ok=True); small = sub/'WebKit6Safari.dylib'
o = objdir/'loader.o'
subprocess.run(base+['-fno-objc-arc', '-fPIC', '-Os', '-Wall', '-Wextra', '-c', 'loader/WebKit6.m', '-o', str(o)], check=True)
far.run(['rsync', '-a', str(o), host+':'+R+'/loader.o'], check=True)
far.run(['ssh', host, 'cd '+R+' && '+LD+' -dylib -install_name /Library/MobileSubstrate/DynamicLibraries/WebKit6Safari.dylib -arch armv7 -iphoneos_version_min 5.0 -sdk_version 6.1 -syslibroot '+shlex.quote(rel(SDK))+' -o loader.dylib loader.o -framework Foundation -framework UIKit -lobjc -lSystem'], check=True)
far.run(['rsync', '-a', host+':'+R+'/loader.dylib', str(small)], check=True); subprocess.run([TC+'/ldid', '-S', str(small)], check=True)
(sub/'WebKit6Safari.plist').write_text('{ Filter = { Bundles = ( "com.apple.UIKit" ); }; }\n')
shutil.rmtree(out/'PreferenceBundles', ignore_errors=True)
pane = out/'Preferences'; pane.mkdir(exist_ok=True); [shutil.copy('loader/'+n, pane/n) for n in ('WebKit6.plist', 'WebKit6.png', 'WebKit6@2x.png')]
# the page in the settings
for name in ('WebKit6Prefs',):
    box = out/('PreferenceBundles/'+name+'.bundle'); box.mkdir(parents=True, exist_ok=True); o = objdir/(name+'.o')
    subprocess.run(base+['-fno-objc-arc', '-fPIC', '-Os', '-Wall', '-Wextra', '-c', 'loader/prefs/'+name+'.m', '-o', str(o)], check=True)
    far.run(['rsync', '-a', str(o), host+':'+R+'/prefs.o'], check=True)
    far.run(['ssh', host, 'cd '+R+' && '+LD+' -bundle -undefined dynamic_lookup -arch armv7 -iphoneos_version_min 5.0 -sdk_version 6.1 -syslibroot '+shlex.quote(rel(SDK))+' -o prefs.bundle prefs.o -framework Foundation -framework CoreFoundation -framework UIKit -lobjc -lSystem'], check=True)
    far.run(['rsync', '-a', host+':'+R+'/prefs.bundle', str(box/name)], check=True); subprocess.run([TC+'/ldid', '-S', str(box/name)], check=True)
    for n in ('prefs/Info.plist', 'prefs/Root.plist', 'WebKit6.png', 'WebKit6@2x.png'): shutil.copy('loader/'+n, box)
# the relay for videos
relay = out/'relay'; relay.mkdir(exist_ok=True); tool = relay/'webkit6-relay'; o = objdir/'relay.o'
subprocess.run(base+['-Os', '-Wall', '-Wextra', '-c', 'safari/relay/relay.c', '-o', str(o)], check=True)
far.run(['rsync', '-a', str(o), host+':'+R+'/relay.o'], check=True)
far.run(['ssh', host, 'cd '+R+' && '+LD+' -execute -arch armv7 -iphoneos_version_min 5.0 -sdk_version 6.1 -syslibroot '+shlex.quote(rel(SDK))+' -o webkit6-relay '+shlex.quote(rel(SDK))+'/usr/lib/crt1.3.1.o relay.o -lSystem'], check=True)
far.run(['rsync', '-a', host+':'+R+'/webkit6-relay', str(tool)], check=True); subprocess.run([TC+'/ldid', '-S', str(tool)], check=True)
shutil.copy('safari/relay/com.aronsz26.webkit6.relay.plist', relay)
# what goes to the developer: a program of its own with its own curl, it has to work when the engine does not
web = pathlib.Path(DEPS)/'armv7/web'; tool = relay/'webkit6-report'; o = objdir/'report.o'
version = next(l.split(': ')[1] for l in open('packaging/ios6/control').read().splitlines() if l.startswith('Version: '))
subprocess.run(base+['-fno-objc-arc', '-Os', '-Wall', '-Wextra', '-DWK6_VERSION="'+version+'"', '-DCURL_STATICLIB', '-I'+str(web/'include'), '-c', 'report/report.m', '-o', str(o)], check=True)
far.run(['rsync', '-a', str(o), host+':'+R+'/report.o'], check=True)
libs = [str(web/'lib'/('lib'+n+'.a')) for n in ('curl', 'nghttp2', 'ssl', 'crypto', 'brotlidec', 'brotlicommon', 'z')]
if host != 'local':
    (W/'work/link-report.txt').write_text('\n'.join(rel(p) for p in libs)+'\n'); far.run(['rsync', '-aL', '--files-from', str(W/'work/link-report.txt'), str(W)+'/', host+':'+R+'/'], check=True)
far.run(['ssh', host, 'cd '+R+' && '+LD+' -execute -arch armv7 -iphoneos_version_min 5.0 -sdk_version 6.1 -dead_strip -syslibroot '+shlex.quote(rel(SDK))+' -o webkit6-report '+shlex.quote(rel(SDK))+'/usr/lib/crt1.3.1.o report.o '
    +' '.join(shlex.quote(rel(p)) for p in libs)+' -framework Foundation -framework CoreFoundation -framework CFNetwork -framework SystemConfiguration -framework Security -lobjc -lSystem'], check=True)
far.run(['rsync', '-a', host+':'+R+'/webkit6-report', str(tool)], check=True); subprocess.run([TC+'/strip', str(tool)], check=True)
here = str(W).encode(); tool.write_bytes(tool.read_bytes().replace(here, b'/build'.ljust(len(here), b'/')))
subprocess.run([TC+'/ldid', '-S', str(tool)], check=True)
shutil.copy('report/com.aronsz26.webkit6.diagnostics.plist', relay)
print(res, sum(p.stat().st_size for p in res.rglob('*') if p.is_file())//1024//1024, 'MB, library', lib.stat().st_size//1024//1024, 'MB')
