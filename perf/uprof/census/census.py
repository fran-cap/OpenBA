# census.py <rundir> <collect name> <full exe> <nm file>: decode the IBS op samples of one collect, name every sampled
# data address from the memory snapshot, and write <rundir>/<name>.samples.pkl (one row per sample of the process).
import bisect, collections, glob, json, os, pickle, re, struct, subprocess, sys
import numpy as np

run, name, exe, nmf = sys.argv[1:5]
W = os.path.dirname(os.path.abspath(__file__))
J = json.load(open(f'{run}/{name}.json'))
pid = J['pid']
base = [m[0] for m in J['modules'] if m[1].lower().endswith('openba.exe')][0]
slide = base - 0x140000000

# section bounds of this exe (they move from build to build)
SEC = {m[1]: (int(m[3], 16), int(m[3], 16) + int(m[2], 16)) for m in re.finditer(
    r'^\s*\d+\s+(\S+)\s+([0-9a-f]{8,16})\s+([0-9a-f]{16})\s', subprocess.run(['objdump', '-h', exe], capture_output=True, text=True).stdout, re.M)}
TEXT, RDATA = SEC['.text'], SEC['.rdata']
DATA = (SEC['.data'][0], SEC['.bss'][1])
IMG = max(b for n, (a, b) in SEC.items() if not n.startswith('.debug')) - 0x140000000

# ---- raw records (112 bytes, header u32 0x00700045 on an 8-byte boundary) -------------------------------------
raw = np.concatenate([np.fromfile(f, dtype=np.uint8) for f in sorted(glob.glob(f'{run}/{name}/cpu/*.prd'))])
q = raw[: len(raw) // 8 * 8].view(np.uint64)
hit = np.nonzero(((q & 0xFFFFFFFF) == 0x00700045))[0]
hit = hit[hit + 14 <= len(q)]
hit = hit[q[hit + 3] == pid]
rec = {k: q[hit + o] for k, o in dict(tid=4, op=7, rip=8, d2=9, d3=10, lin=11).items()}
N = len(hit)
d3 = rec['d3']
S = dict(tid=rec['tid'].astype(np.int64), rip=rec['rip'], lin=rec['lin'],
         t2r=(rec['op'] >> np.uint64(16)) & np.uint64(0xFFFF),
         ld=(d3 & 1) != 0, st=(d3 & 2) != 0, tlb1=(d3 & 4) != 0, tlb2=(d3 & 8) != 0, miss=(d3 & 0x80) != 0,
         linok=(d3 & (1 << 17)) != 0, l2miss=(d3 & (1 << 20)) != 0, swpf=(d3 & (1 << 21)) != 0,
         lat=((d3 >> np.uint64(32)) & np.uint64(0xFFFF)).astype(np.int64),
         tlat=(d3 >> np.uint64(48)).astype(np.int64),   # L1 DTLB refill latency, cycles
         src=((rec['d2'] & 7) | (((rec['d2'] >> np.uint64(6)) & 3) << 3)).astype(np.int64))
S['t2r'] = S['t2r'].astype(np.int64)
print(f'{N} op samples of pid {pid}; loads {S["ld"].sum()} L1-miss loads {(S["ld"] & S["miss"]).sum()} swpf {S["swpf"].sum()}')

# ---- snapshot -------------------------------------------------------------------------------------------------
mem = np.memmap(f'{run}/{name}.bin', dtype=np.uint8, mode='r')
R = sorted(J['regions'])
rb = [r[0] for r in R]


def region(a):
    i = bisect.bisect_right(rb, a) - 1
    return R[i] if i >= 0 and a < R[i][0] + R[i][1] else None


def rd(a, n):
    r = region(a)
    if not r or a + n > r[0] + r[1]:
        return None
    o = r[5] + a - r[0]
    return mem[o:o + n]


def u64(a):
    b = rd(a, 8)
    return int(b.view(np.uint64)[0]) if b is not None else 0


# ---- symbols --------------------------------------------------------------------------------------------------
vt = {}; dsym = []
for l in open(nmf, encoding='utf-8', errors='replace'):
    m = re.match(r'([0-9a-f]{16}) (\w) (.*)$', l.rstrip('\n'))
    if not m:
        continue
    a = int(m[1], 16); t = m[2]; s = m[3]
    if s.startswith('vtable for '):
        vt[a] = s[11:]
    if DATA[0] <= a < DATA[1] and t in 'bBdDrRV' and not s.startswith('.'):
        dsym.append((a, s))
vs = sorted(vt); dsym.sort(); da = [x[0] for x in dsym]


def vtname(p):
    p -= slide
    if not RDATA[0] <= p < RDATA[1]:
        return None
    i = bisect.bisect_right(vs, p) - 1
    if i < 0 or p - vs[i] > 0x2000:
        return None
    return vt[vs[i]] if p - vs[i] == 16 else None


# ---- the arena: walk the boundary tags -----------------------------------------------------------------------
sing = [int(l[:16], 16) for l in open(nmf, encoding='utf-8', errors='replace') if l.rstrip().endswith(' System::MemoryAllocator::_singleton')][0]
A = u64(sing + slide)
rng = u64(A); cnt = u64(A + 8) & 0xFFFFFFFF
starts = []; sizes = []; free = []; arena = []
for i in range(cnt):
    b, e, c = u64(rng + 24 * i), u64(rng + 24 * i + 8), u64(rng + 24 * i + 16)
    r = region(b)
    end = min(e, b + c)
    arena.append((b, end))
    blob = rd(b, min(end, r[0] + r[1]) - b).view(np.uint64)
    p = 0; n = len(blob); w = blob
    while p < n:
        t = int(w[p]); s = (t & 0x1FFFFFFFFFF) * 4
        if s < 8 or s & 7:
            print('arena walk broke at %x' % (b + p * 8)); break
        starts.append(b + p * 8 + 8); sizes.append(s - 8); free.append(bool(t & (1 << 45)))
        p += s // 8
starts = np.array(starts, dtype=np.uint64); sizes = np.array(sizes, dtype=np.uint64); free = np.array(free)
print(f'arena ranges {cnt}: {len(starts)} blocks, live {(~free).sum()} = {sizes[~free].sum() / 1e6:.0f} MB')

# type of every live block (first qword = vptr)
order = np.argsort(starts); starts = starts[order]; sizes = sizes[order]; free = free[order]
btype = {}
hist = collections.Counter(); histb = collections.Counter()
for i in range(len(starts)):
    if free[i] or sizes[i] < 8:
        continue
    v = vtname(u64(int(starts[i])))
    if v:
        btype[i] = v; hist[v] += 1; histb[v] += int(sizes[i]) + 8
print('typed blocks', len(btype), hist.most_common(12))

# ---- sampled addresses -> block -------------------------------------------------------------------------------
lin = S['lin']; idx = np.searchsorted(starts, lin, side='right').astype(np.int64) - 1
inb = (idx >= 0) & (lin < starts[np.clip(idx, 0, None)] + sizes[np.clip(idx, 0, None)])
inb &= S['linok']
need = sorted({int(i) for i in np.unique(idx[inb]) if int(i) not in btype and not free[int(i)]})
print('untyped blocks sampled', len(need))

# owners: every word in arena / exe data equal to a needed block's start (or start+8, start+16)
keys = {}
for i in need:
    s = int(starts[i])
    for d in (0, 8, 16):
        keys.setdefault(s + d, (i, d))
karr = np.array(sorted(keys), dtype=np.uint64)
owners = collections.defaultdict(list)


def scan(b, n, what):
    blob = rd(b, n)
    if blob is None or not len(karr):
        return
    w = blob[: n // 8 * 8].view(np.uint64)
    for s in range(0, len(w), 1 << 22):
        c = w[s:s + (1 << 22)]
        cand = np.nonzero((c >= karr[0]) & (c <= karr[-1]))[0]
        if not len(cand):
            continue
        v = c[cand]; j = np.searchsorted(karr, v); ok = karr[np.clip(j, 0, len(karr) - 1)] == v
        for o, val in zip(cand[ok], v[ok]):
            i, d = keys[int(val)]
            if len(owners[i]) < 64:
                owners[i].append((b + (s + int(o)) * 8, d, what))


for r in R:
    isarena = any(r[0] < e and b < r[0] + r[1] for b, e in arena)
    inexe = base <= r[0] < base + IMG
    if isarena or inexe:
        scan(r[0], r[1], 'exe' if inexe else 'arena')
print('owned', len(owners))

NEEDF = set()
# CRT-heap data (std::vector and friends): the nearest pointer at or below the address held by the exe's globals
hv = []; ha = []
for r in R:
    if base <= r[0] < base + IMG:
        w = rd(r[0], r[1])[: r[1] // 8 * 8].view(np.uint64)
        o = np.nonzero((w > 0x10000) & (w < (1 << 47)) & ((w < base) | (w > base + IMG)))[0]
        hv.append(w[o]); ha.append(r[0] + o * 8)
hv = np.concatenate(hv); ha = np.concatenate(ha); o_ = np.argsort(hv, kind='stable'); hv = hv[o_]; ha = ha[o_]
sp = {}
def heap_owner(a, r):
    i = int(np.searchsorted(hv, a, side='right')) - 1
    while i >= 0 and i - 1 >= 0 and hv[i - 1] == hv[i]: i -= 1
    if i < 0 or int(hv[i]) < r[0] or a - int(hv[i]) > (1 << 26): return None
    return sym(int(ha[i])), a - int(hv[i])


def sym(a):
    a -= slide
    i = bisect.bisect_right(da, a) - 1
    if i < 0:
        return 'exe:%x' % a
    return re.sub(r'\(.*?\)', '()', dsym[i][1]) + ('+0x%x' % (a - da[i]) if a - da[i] else '')


memo = {}


def label(i, depth=0):
    """(kind, name) of block i: its class, or what points at it."""
    if i in memo:
        return memo[i]
    if i in btype:
        return ('T', btype[i], 0)
    memo[i] = ('U', 'untyped[%d]' % int(sizes[i]), 0)
    best = None
    for a, d, what in owners.get(i, ()):
        if what == 'exe':
            c = (0 if d == 0 else 1, ('G', sym(a), d))
        else:
            j = int(np.searchsorted(starts, a, side='right')) - 1
            if j < 0 or free[j] or a >= int(starts[j]) + int(sizes[j]) or j == i:
                continue
            o = a - int(starts[j])
            if j in btype:
                c = (0 if d == 0 else 1, ('P', btype[j], o)); NEEDF.add((btype[j], o))
            elif depth < 2:
                n = label(j, depth + 1)
                # an element of an array: the offset inside it says nothing across elements
                c = (3 + (n[0] == 'U'), ('E', n[:3], o % 8 if 0 else 0))
            else:
                continue
        if best is None or c[0] < best[0]:
            best = c
    if best:
        memo[i] = best[1]
    return memo[i]


rows = []
for n in range(N):
    if not S['linok'][n]:
        rows.append(None); continue
    a = int(lin[n])
    if inb[n]:
        i = int(idx[n]); o = a - int(starts[i])
        if free[i]:
            rows.append(('F', 'freed block', o, 0)); continue
        L = label(i)
        if L[0] == 'T':
            NEEDF.add((L[1], o))
        rows.append((L[0], L[1], o, L[2]))
    elif base <= a < base + IMG:
        rows.append(('X', sym(a & ~7), 0, 0))
    elif any(b <= a < e for b, e in arena):
        rows.append(('F', 'arena tag / hole', 0, 0))
    elif a >> 47:
        rows.append(('K', 'kernel', 0, 0))
    else:
        r = region(a)
        if r is None:
            rows.append(('O', 'other (unsnapped: mapped / GPU / module)', 0, 0))
        else:
            z = heap_owner(a, r)
            rows.append(('V', z[0], z[1], 0) if z else ('H', 'crt heap / stack', a - r[4], int(r[4])))

# code: function (innermost inline), outer function, file:line
urip = np.unique(S['rip']); inexe = [int(x) for x in urip if TEXT[0] <= int(x) - slide < TEXT[1]]
txt = subprocess.run(['addr2line', '-a', '-i', '-f', '-C', '-e', exe], input='\n'.join('0x%x' % (x - slide) for x in inexe) + '\n',
                     capture_output=True, text=True, errors='replace').stdout.split('\n')
code = {}; cur = None
for l in txt:
    if re.match(r'0x[0-9a-f]{16}$', l.strip()):
        cur = int(l, 16) + slide; code[cur] = []
    elif cur is not None and l:
        code[cur].append(l)
code = {a: [(c[j], os.path.basename(c[j + 1]).split(' (')[0]) for j in range(0, len(c) - 1, 2)] for a, c in code.items()}

# DWARF members
inp = f'{run}/{name}.ft.in'; outp = f'{run}/{name}.ft.out'
open(inp, 'w').write(''.join('%s\t%d\n' % x for x in sorted(NEEDF)))
env = dict(os.environ, FT_IN=inp, FT_OUT=outp)
subprocess.run(['gdb', '-batch', '-x', W + '/ftypes.py', exe], env=env, capture_output=True)
fld = {}
for l in open(outp):
    t, o, p, s = l.rstrip('\n').split('\t'); fld[(t, int(o))] = (p, int(s))
pickle.dump(dict(S=S, rows=rows, arena=arena, code=code, fld=fld, hist=hist, histb=histb, base=base,
                 modules=J['modules'], t0=json.load(open(f'{run}/{name}.t0.json')), t1=json.load(open(f'{run}/{name}.t1.json'))),
            open(f'{run}/{name}.samples.pkl', 'wb'))
print('done')
