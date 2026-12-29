# frames.py: the string a site pattern is matched against, "<function without arguments> @<source file>".
# addr2line prints a template instance without its namespace or class (WalkPrefetchStaged<...>, not
# EntityList::...), so a pattern that names only the scope misses it. Give such a site its file as well.
import os
import re


def frame(name, where):
    name = re.sub(r'\(.*', '', name.replace('(anonymous namespace)', '<anon>'))
    return '%s @%s' % (name, os.path.basename(where.split(' (')[0]).split(':')[0])


def matcher(pattern):
    """True when any inline frame of an address matches; the empty pattern takes every address."""
    rx = re.compile(pattern)
    return lambda frames: not pattern or any(rx.search(f) for f in frames)
