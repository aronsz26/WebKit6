#!/usr/bin/env python3
"""builds the engine as a library for safari and the other apps: . env.sh && python3 scripts/ios6/build_safari.py  ->  out/safari/
sources, flags and resources are listed in build.toml, safari/*.m and apps/*.m come on top. linked with ld64 on a linux box, apple's current linker makes no branch islands for more than 16 MB of armv7 code"""
import os, sys, tomllib, subprocess, shutil, shlex, pathlib, concurrent.futures as cf
S = pathlib.Path(__file__).resolve().parents[2]; os.chdir(S)
W = pathlib.Path(os.environ['WEBKIT6_ROOT']).resolve()
T = tomllib.load(open('build.toml', 'rb'))
TC, SDK, DEPS = os.environ['WEBSIX_TC'], os.environ['WEBSIX_SDK_V7'], os.environ['WEBSIX_CORE_DEPS']
base = [TC+'/clang', '-target', 'armv7-apple-ios5.0', '-mcpu=cortex-a9', '-B', TC, '-mlinker-version=253', '-isysroot', SDK]
exp = lambda a: a.replace('${DEPS}', DEPS).replace('${slice}', 'armv7')
app = T['library']; objdir = W/'work/safariobj'; objdir.mkdir(parents=True, exist_ok=True)
# WEBKIT6_LD_HOST=local links here with an ld64 built from cctools-port (WEBKIT6_LD), nothing travels
class Here:
    def run(self, a, **k):
        if host != 'local': return subprocess.run(a, **k)
        if a[0] == 'ssh':
            command = shlex.split(a[2])
            if command[:3] != ['cd', R, '&&']:
                sys.exit('unexpected linker command')
            command[3] = os.path.expanduser(command[3])
            return subprocess.run(command[3:], cwd=W, **k)
        src, dst = a[-2], a[-1]
        if dst.startswith(host+':'):
            if '--files-from' in a or src.endswith('/'): return subprocess.CompletedProcess(a, 0)
            return subprocess.run(['cp', src, str(W/dst.split(R+'/', 1)[1])], **k)
        return subprocess.run(['cp', str(W/src.split(R+'/', 1)[1]), dst], **k)
def hide(f):
    data = f.read_bytes()
    roots = {S, W, pathlib.Path(DEPS).resolve()}
    for name in ('WEBSIX_CORE_SOURCES', 'WEBSIX_WEB_DEPS_BUILD'):
        if os.environ.get(name):
            roots.add(pathlib.Path(os.environ[name]).resolve())
    for root in sorted(roots, key=lambda path: len(path.parts), reverse=True):
        here = os.fsencode(root) + b'/'
        if here not in data:
            continue
        if len(here) < len(b'/build/'):
            sys.exit('build root too short to remove from binary')
        data = data.replace(here, b'/build/'.ljust(len(here), b'/'))
    f.write_bytes(data)
far = Here(); host = os.environ['WEBKIT6_LD_HOST']; R = 'webkit6-link'; LD = os.environ.get('WEBKIT6_LD', '~/theos/toolchain/linux/iphone/bin/ld'); rel = lambda p: os.path.relpath(p, W); out = W/'out/safari'; res = out/'webkit6'; lib = res/'WebKit6Safari.dylib'
def sync_sdk():
    if host == 'local':
        return
    sdk = pathlib.Path(SDK).resolve()
    if not sdk.is_relative_to(W) or sdk == W:
        sys.exit('remote linking needs WEBSIX_SDK_V7 inside WEBKIT6_ROOT')
    subprocess.run(['rsync', '-aR', '--exclude', '*.h', str(W)+'/./'+rel(sdk)+'/', host+':'+R+'/'], check=True)

if sys.argv[1:] not in ([], ['loader']):
    sys.exit('usage: build_safari.py [loader]')
if LD.startswith('~/'):
    LD = '~/' + shlex.quote(LD[2:])
else:
    LD = shlex.quote(LD)
if not sys.argv[1:]:
    B = pathlib.Path(os.environ['WEBSIX_WEBCORE_IOS_BUILD'])/'armv7'
    if not (B/'build.ninja').is_file():
        sys.exit(f'missing {B}/build.ninja, run scripts/build_webcore_ios.sh graphics first')
    subprocess.run([sys.executable, '-B', 'scripts/export_link_line.py', str(B), 'build/armv7/link.rsp'], check=True)
    files = app['files']+['safari/W6SafariEnvironment.m', 'safari/W6SafariPage.m', 'safari/W6SafariHooks.m', 'safari/W6Warm.m', 'apps/W6WebClip.m', 'apps/W6AppsPage.m', 'apps/W6AppsHooks.m']
    headers = [p for d in ('app', 'core', 'core/core', 'safari', 'apps') for p in pathlib.Path(d).glob('*.h')]
    hdr = max(p.stat().st_mtime_ns for p in headers + [pathlib.Path('build.toml'), pathlib.Path(__file__)])
    def cc(f):
        o = objdir/(f.replace('/', '_')+'.o')
        if o.exists() and o.stat().st_mtime_ns > max(hdr, os.stat(f).st_mtime_ns):
            return o, 0, ''
        r = subprocess.run(base+[exp(a) for a in app['cflags']]+['-Wno-deprecated-declarations', '-include', 'safari/W6SafariPrefix.h', '-c', f, '-o', str(o)], capture_output=True, text=True)
        return o, r.returncode, r.stderr
    objs, bad = [], False
    with cf.ThreadPoolExecutor(8) as ex:
        for o, rc, err in ex.map(cc, files):
            objs.append(str(o))
            if rc: bad = True; print(err[:4000])
    if bad: sys.exit('compile failed')
    words = [w if not (w.endswith(('.a', '.o')) and not w.startswith('/')) else str(B/w) for w in shlex.split(open('build/armv7/link.rsp').read())]
    dirs = [w[2:] for w in words if w.startswith('-L/')]
    words = [next((d+'/lib'+w[2:]+'.a' for d in dirs if w.startswith('-l') and os.path.exists(d+'/lib'+w[2:]+'.a')), w) for w in words if not w.startswith('-L/')]
    need = objs+[w for w in words if w.startswith('/')]
    listing = W/'work/link-safari.txt'; listing.write_text('\n'.join(sorted({rel(p) for p in need}))+'\n')
    far.run(['rsync', '-aL', '--files-from', str(listing), str(W)+'/', host+':'+R+'/'], check=True)
    sync_sdk()
    # only the entry points are exported, or dyld merges our weak c++ symbols with those of apple's javascriptcore
    args = ['-dylib', '-install_name', '/private/var/lib/webkit6/WebKit6Safari.dylib', '-exported_symbol', '_webkit6_safari_start', '-exported_symbol', '_webkit6_apps_start',
            '-arch', 'armv7', '-iphoneos_version_min', '5.0', '-sdk_version', '6.1', '-syslibroot', rel(SDK), '-search_paths_first', '-headerpad_max_install_names', '-dead_strip',
            '-map', 'WebKit6Safari.map', '-o', 'WebKit6Safari.dylib']+[rel(o) for o in objs]
    for w in words:
        if w.startswith('-Wl,'): args += w[4:].split(',')
        elif w.startswith('/'): args.append(rel(w))
        else: args.append(w)
    for f in ('UIKit', 'QuartzCore', 'AVFoundation', 'CoreMedia', 'CoreGraphics', 'Foundation', 'CoreLocation', 'SystemConfiguration', 'Security'): args += ['-framework', f]
    args += ['-lobjc', '-lSystem']
    r = far.run(['ssh', host, 'cd '+R+' && '+LD+' '+shlex.join(args)], capture_output=True, text=True)
    lines = [l for l in r.stderr.splitlines() if 'was built for newer' not in l and 'was built for iOS' not in l]
    print('\n'.join(l[:300] for l in lines[:60]))
    if r.returncode: sys.exit('link failed')
    if (res/'data').exists():
        sys.exit('refusing to remove a profile from the staging folder')
    if out.exists():
        shutil.rmtree(out)
    res.mkdir(parents=True)
    # the last build is still here, so only what changed travels
    far.run(['rsync', '-az', host+':'+R+'/WebKit6Safari.dylib', 'build/armv7/WebKit6Safari.unstripped'], check=True)
    subprocess.run(['cp', 'build/armv7/WebKit6Safari.unstripped', str(lib)], check=True)
    subprocess.run([TC+'/strip', '-x', '-S', str(lib)], check=True)
    # asserts carry the build folder, nobody needs to know it. same length, so nothing moves
    hide(lib)
    subprocess.run([TC+'/ldid', '-S', str(lib)], check=True)
    for p in map(pathlib.Path, app['resources']):
        (shutil.copytree if p.is_dir() else shutil.copy)(p, res/p.name)
    shutil.copy('LICENSE', res/'LICENSE')
    # apple's emoji may not be passed on, NotoColorEmoji.ttf takes their place
    (res/'fonts/AppleColorEmoji.ttf').unlink(missing_ok=True)
else:
    sync_sdk()

# the small loader for substrate
sub = out/'DynamicLibraries'; sub.mkdir(parents=True, exist_ok=True); small = sub/'WebKit6Safari.dylib'
o = objdir/'loader.o'
subprocess.run(base+['-fno-objc-arc', '-fPIC', '-Os', '-Wall', '-Wextra', '-c', 'loader/WebKit6.m', '-o', str(o)], check=True)
far.run(['rsync', '-a', str(o), host+':'+R+'/loader.o'], check=True)
far.run(['ssh', host, 'cd '+R+' && '+LD+' -dylib -install_name /Library/MobileSubstrate/DynamicLibraries/WebKit6Safari.dylib -arch armv7 -iphoneos_version_min 5.0 -sdk_version 6.1 -syslibroot '+shlex.quote(rel(SDK))+' -o loader.dylib loader.o -framework Foundation -framework UIKit -lobjc -lSystem'], check=True)
far.run(['rsync', '-a', host+':'+R+'/loader.dylib', str(small)], check=True); subprocess.run([TC+'/ldid', '-S', str(small)], check=True)
(sub/'WebKit6Safari.plist').write_text('{ Filter = { Bundles = ( "com.apple.UIKit" ); }; }\n')
if (out/'PreferenceBundles').exists():
    shutil.rmtree(out/'PreferenceBundles')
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
hide(tool)
subprocess.run([TC+'/ldid', '-S', str(tool)], check=True)
shutil.copy('report/com.aronsz26.webkit6.diagnostics.plist', relay)
if not sys.argv[1:]:
    print(res, sum(p.stat().st_size for p in res.rglob('*') if p.is_file())//1024//1024, 'MB, library', lib.stat().st_size//1024//1024, 'MB')
else:
    print('loader, preferences and helpers:', out)
