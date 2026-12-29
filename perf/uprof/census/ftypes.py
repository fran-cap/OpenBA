# gdb -batch -x ftypes.py: for each "<type>\t<offset>" of FT_IN print the member path at that offset.
import gdb, os
cache = {}
def T(n):
    if n not in cache:
        t = None
        for q in (n, 'struct ' + n, 'class ' + n):
            try: t = gdb.lookup_type(q).strip_typedefs(); break
            except gdb.error: pass
        cache[n] = t
    return cache[n]
def path(t, off, depth=0):
    t = t.strip_typedefs()
    if depth > 9: return ''
    if t.code == gdb.TYPE_CODE_ARRAY:
        e = t.target()
        if e.strip_typedefs().sizeof == 0: return ''
        return '[%d]' % (off // e.sizeof) + path(e, off % e.sizeof, depth + 1)
    if t.code not in (gdb.TYPE_CODE_STRUCT, gdb.TYPE_CODE_UNION): return ''
    for f in t.fields():
        if not hasattr(f, 'bitpos'): continue
        o = f.bitpos // 8; s = f.type.strip_typedefs().sizeof
        if o <= off < o + max(s, 1):
            sub = path(f.type, off - o, depth + 1)
            if f.is_base_class: 
                return (sub if sub else '.<%s>' % f.name)
            return '.' + (f.name or '<anon>') + sub
    return '.<pad>'
with open(os.environ['FT_OUT'], 'w') as o:
    for l in open(os.environ['FT_IN']):
        n, off = l.rstrip('\n').split('\t'); t = T(n)
        if t is None: o.write('%s\t%s\t?\t0\n' % (n, off)); continue
        o.write('%s\t%s\t%s\t%d\n' % (n, off, path(t, int(off)), t.sizeof))
