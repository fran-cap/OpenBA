#!/usr/bin/env python3
"""check_tree_rules.py -- the AGENTS.md rules a script can decide. Read-only; run from anywhere.

    python tools/check_tree_rules.py             # verdict: exit 1 when a rule is broken
    python tools/check_tree_rules.py --selftest  # each rule must catch a planted violation

  getenv     section 3: only src/app/options.cpp reads the environment.
  platform   section 4: no platform #if in src/app, src/game or src/engine. PLATFORM_IFS holds the
             ones that predate the rule, per file: a file may not go above its number, and a file that
             is not listed has none. Lower a number when the file falls below it.
  content    section 1: files of the kinds game content comes in. Some kinds are never tracked; the
             others (images, fonts, .rsc) only where this project keeps its own. This checks WHERE a file
             is, not who made it: a retail texture put in an allowed directory still needs a reviewer.

Comments do not count (tools/acceptance/codegrep.py strips them). third_party/ is not looked at.
"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools', 'acceptance'))
import codegrep  # noqa: E402

CODE_EXTS = ('.cpp', '.h', '.hpp', '.inc', '.c', '.mm')

GETENV = re.compile(r'\b(?:_w|secure_)?getenv(?:_s)?\s*\(|\b_w?dupenv_s\s*\(')
GETENV_ALLOWED = {'src/app/options.cpp'}

PLATFORM = re.compile(r'^\s*#\s*(?:if|ifdef|ifndef|elif)\b.*'
                      r'\b(?:_WIN32|_WIN64|__MINGW32__|__APPLE__|__linux__|__ANDROID__|TARGET_OS_\w+)\b')
PLATFORM_DIRS = ('src/app/', 'src/game/', 'src/engine/')
PLATFORM_IFS = {
    'src/app/main.cpp': 6,
    'src/app/one_write_stdio.h': 1,
    'src/app/runtime_init.cpp': 2,
    'src/app/video_interface.cpp': 2,
    'src/engine/system/MemoryAllocator.h': 1,
    'src/engine/system/error.cpp': 1,
    'src/game/Object/exe_type.h': 1,
    'src/game/Object/factory_registration.cpp': 1,
}

NEVER = ('.pkg', '.pkm', '.crs', '.sav', '.dds', '.tga', '.fbx', '.wav', '.ogg', '.mp3', '.wma', '.xwm',
         '.cso', '.dxbc', '.fxc', '.exe', '.dll')
PLACED = ('.rsc', '.png', '.jpg', '.jpeg', '.bmp', '.ico', '.icns', '.ttf', '.otf')
PLACES = ('android/app/src/main/res/', 'images/', 'src/app/', 'src/ext/', 'src/render/', 'tools/', 'docs/')


def getenv_findings(files):
    out = []
    for path, code in files:
        if path.startswith('src/') and path not in GETENV_ALLOWED:
            for n, line in enumerate(code.split('\n'), 1):
                if GETENV.search(line):
                    out.append('%s:%d: reads the environment; add a field to Options (src/app/options.h)' % (path, n))
    return out


def platform_findings(files):
    out = []
    for path, code in files:
        if not path.startswith(PLATFORM_DIRS):
            continue
        hits = [n for n, line in enumerate(code.split('\n'), 1) if PLATFORM.search(line)]
        allowed = PLATFORM_IFS.get(path, 0)
        if len(hits) > allowed:
            out.append('%s: %d platform #if (allowed %d), lines %s; use a Platform:: hook'
                       % (path, len(hits), allowed, ', '.join(map(str, hits))))
        elif len(hits) < allowed:
            print('note: %s has %d platform #if; lower its PLATFORM_IFS row from %d' % (path, len(hits), allowed))
    return out


def content_findings(paths):
    out = []
    for path in paths:
        ext = os.path.splitext(path)[1].lower()
        if ext in NEVER:
            out.append('%s: a %s file is never tracked' % (path, ext))
        elif ext in PLACED and not path.startswith(PLACES):
            out.append('%s: a %s file outside the directories this project keeps its own in' % (path, ext))
    return out


def tracked():
    raw = subprocess.run(['git', '-C', ROOT, 'ls-files', '-z'], check=True, stdout=subprocess.PIPE).stdout
    paths = [p for p in raw.decode('utf-8').split('\0') if p]
    return [p for p in paths if not p.startswith('third_party/')]


def read_code(paths):
    files = []
    for p in paths:
        if p.startswith('src/') and p.endswith(CODE_EXTS):
            full = os.path.join(ROOT, p)
            if os.path.exists(full):   # deleted in the work tree, not yet in the index
                with open(full, encoding='utf-8', errors='replace') as f:
                    text = f.read()
                # Only a file that names one of the words needs its comments stripped.
                if 'env' in text or '#' in text and PLATFORM_WORDS.search(text):
                    files.append((p, codegrep.strip(text)))
    return files


PLATFORM_WORDS = re.compile(r'_WIN32|_WIN64|__MINGW32__|__APPLE__|__linux__|__ANDROID__|TARGET_OS_')


def selftest():
    cases = [
        ('getenv call', getenv_findings([('src/game/a.cpp', 'auto* v = std::getenv("X");')]), 1),
        ('getenv in options.cpp', getenv_findings([('src/app/options.cpp', 'std::getenv(name);')]), 0),
        ('getenv in a comment', getenv_findings([('src/game/a.cpp', codegrep.strip('// getenv("X")\n'))]), 0),
        ('new platform #if', platform_findings([('src/game/a.cpp', '#if defined(_WIN32)\n#endif')]), 1),
        ('one above the row', platform_findings([('src/engine/system/error.cpp', '#ifdef _WIN32\n#endif\n' * 2)]), 1),
        ('at the row', platform_findings([('src/engine/system/error.cpp', '#ifdef _WIN32\n#endif\n')]), 0),
        ('platform twin', platform_findings([('src/platform/win/a.cpp', '#ifdef _WIN32\n')]), 0),
        ('a save', content_findings(['docs/x/Auto.SAV']), 1),
        ('an image in src/game', content_findings(['src/game/UI/x.png']), 1),
        ('an extension icon', content_findings(['src/ext/ui/x.png']), 0),
    ]
    bad = [name for name, got, want in cases if len(got) != want]
    print('selftest: %d cases, %d wrong%s' % (len(cases), len(bad), ': ' + ', '.join(bad) if bad else ''))
    return 1 if bad else 0


def main():
    if '--selftest' in sys.argv[1:]:
        return selftest()
    paths = tracked()
    files = read_code(paths)
    findings = getenv_findings(files) + platform_findings(files) + content_findings(paths)
    for f in findings:
        print(f)
    print('check_tree_rules: %d tracked files, %d finding(s)' % (len(paths), len(findings)))
    return 1 if findings else 0


if __name__ == '__main__':
    sys.exit(main())
