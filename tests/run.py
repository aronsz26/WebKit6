#!/usr/bin/env python3
"""runs the tests listed in build.toml on this computer: python3 tests/run.py [name ..]"""
import os, sys, subprocess, tempfile, tomllib, concurrent.futures as cf
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
tests = tomllib.load(open('build.toml', 'rb'))['test']

def run(name):
    t = tests[name]
    if 'run' in t:
        r = subprocess.run([sys.executable if a == 'python3' else a for a in t['run']], capture_output=True, text=True, env=dict(os.environ, HOST_CC=os.environ.get('HOST_CC', 'cc')))
        return name, r.returncode, r.stdout + r.stderr
    with tempfile.TemporaryDirectory() as d:
        san = ['-fsanitize=' + t['sanitize'], '-fno-sanitize-recover=all'] if 'sanitize' in t else []
        cpp = any(f.endswith('.cpp') for f in t['src'])
        mac = ['-D_DARWIN_C_SOURCE='] if sys.platform == 'darwin' else []
        libs = ['-l' + l for l in t.get('libs', []) if not (sys.platform == 'darwin' and l == 'stdc++')]
        r = subprocess.run(['c++' if cpp else 'cc', *t.get('cflags', []), *mac, *san, *t['src'], *libs, '-o', d + '/t'], capture_output=True, text=True)
        if not r.returncode:
            r = subprocess.run([d + '/t'], capture_output=True, text=True)
        return name, r.returncode, r.stdout + r.stderr

bad = 0
with cf.ThreadPoolExecutor(6) as ex:
    for name, code, out in ex.map(run, sys.argv[1:] or tests):
        print('ok  ' if not code else 'FAIL', name)
        if code:
            bad += 1
            print(out[-1500:])
sys.exit(bad > 0)
