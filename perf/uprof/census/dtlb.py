# dtlb.py legs <exe> <rundir>...       per leg and thread: DTLB / ITLB events (PMU) and load DTLB misses with refill latency (IBS)
# dtlb.py fields <rundir>/dense.samples.pkl [top]   where the loads that miss both DTLB levels fall, by type.field (census.py first)
# A leg directory holds pmc/ (pmcx76, xc1, x45 umask 0x0f and 0xf0, x84, x85 umask 0x07), dense/ (ibs-op, interval 50000)
# and pid.txt ("<pid> <image base> ..."). Events are scaled by the intervals below; one IBS sample stands for 50,000 ops.
import collections
import glob
import pickle
import subprocess
import sys

import numpy as np

from frames import frame, matcher

EVENTS = {0x76: ('cyc', 250000), 0xc1: ('ops', 250000), 0x0f45: ('l2hit', 25000), 0xf045: ('walk', 25000),
          0x84: ('il2hit', 25000), 0x785: ('iwalk', 25000)}   # 25,000 is uProf's minimum for these
IBS_INTERVAL = 50000
LARGE = 192 << 20   # kLargeBudget, src/platform/win/allocator_win.cpp
U64 = np.uint64


def records(directory, header, words, pid):
    files = sorted(glob.glob(directory + '/cpu/*.prd'))
    raw = np.concatenate([np.fromfile(f, dtype=np.uint8) for f in files])
    q = raw[:len(raw) // 8 * 8].view(U64)
    at = np.nonzero((q & U64(0xFFFFFFFF)) == header)[0]
    at = at[at + words <= len(q)]
    return q, at[q[at + 3] == pid]


def symbolize(exe, addresses, slide):
    text = '\n'.join('0x%x' % (int(a) - slide) for a in addresses) + '\n'
    out = subprocess.run(['addr2line', '-a', '-i', '-f', '-C', '-e', exe], input=text, capture_output=True,
                         text=True, errors='replace').stdout.split('\n')
    code = {}
    lines = []
    for line in out:
        if line.startswith('0x') and len(line.strip()) == 18:
            lines = code.setdefault(int(line, 16) + slide, [])
        elif line:
            lines.append(line)
    return {a: [frame(c[i], c[i + 1]) for i in range(0, len(c) - 1, 2)] for a, c in code.items()}


class Leg:
    def __init__(self, run, exe):
        self.run = run
        pid, base = [int(x) for x in open(run + '/pid.txt').read().split()[:2]]
        q, at = records(run + '/pmc', 0x300045, 6, pid)
        self.event = (q[at + 2] & U64(0xFFFF)).astype(np.int64)
        self.ptid = q[at + 4].astype(np.int64)
        self.prip = q[at + 5]
        q, at = records(run + '/dense', 0x700045, 14, pid)
        self.tid = q[at + 4].astype(np.int64)
        self.rip = q[at + 8]
        d = q[at + 10]
        self.load = (d & U64(1)) != 0
        self.tlb1 = (d & U64(4)) != 0
        self.tlb2 = (d & U64(8)) != 0
        self.big = (d & U64(0x50)) != 0          # translated by a 2 MB entry of the L1 or the L2 DTLB
        self.tlat = (d >> U64(48)).astype(np.int64)
        both = np.unique(np.concatenate([self.prip, self.rip]))
        inexe = both[(both >= base) & (both < base + 0xA00000)]
        self.code = symbolize(exe, inexe, base - 0x140000000)
        self.main = self.owner('EntityList::')
        self.render = self.owner('ExtDrawItemList')

    def mask(self, pattern, rips):
        hit = matcher(pattern)
        u, inverse = np.unique(rips, return_inverse=True)
        return np.array([hit(self.code.get(int(a), ['[module]'])) for a in u])[inverse]

    def owner(self, pattern):
        return collections.Counter(self.tid[self.mask(pattern, self.rip)].tolist()).most_common(1)[0][0]

    def pmu(self, keep):
        return {n: int((keep & (self.event == e)).sum()) * w for e, (n, w) in EVENTS.items()}


def legs(exe, runs):
    for run in runs:
        leg = Leg(run, exe)
        print('\n%s  2 MB translations on sampled TLB hits %.1f%% of loads' % (run, 100 * (leg.big & leg.load).sum() / leg.load.sum()))
        print('%-8s %8s %8s %7s | per 1000 ops: %7s %7s %7s %7s | IBS loads %6s %6s %7s %7s %8s' % (
            'thread', 'Mcyc', 'Mops', 'cyc/op', 'L2hit', 'walk', 'iL2hit', 'iwalk', 'L1m', 'L2m', 'latL2h', 'latwalk', 'walk%cyc'))
        rows = [('main', leg.ptid == leg.main, leg.tid == leg.main), ('render', leg.ptid == leg.render, leg.tid == leg.render),
                ('other', ~np.isin(leg.ptid, [leg.main, leg.render]), ~np.isin(leg.tid, [leg.main, leg.render]))]
        for name, p, s in rows:
            k = leg.pmu(p)
            s = s & leg.load
            hit, walk = s & leg.tlb1 & ~leg.tlb2, s & leg.tlb2
            per = [1000 * k[e] / k['ops'] for e in ('l2hit', 'walk', 'il2hit', 'iwalk')]
            mean = [leg.tlat[m].mean() if m.any() else 0 for m in (hit, walk)]
            # the walks' cycles against the thread's: PMU walks times the mean refill latency IBS saw
            print('%-8s %8.0f %8.0f %7.4f |               %7.3f %7.3f %7.3f %7.3f | %9d %6d %6d %7.1f %7.1f %8.2f' % (
                name, k['cyc'] / 1e6, k['ops'] / 1e6, k['cyc'] / k['ops'], *per, s.sum(), hit.sum(), walk.sum(), *mean,
                100 * k['walk'] * mean[1] / k['cyc']))


# Where an address lies, from the row kinds of census.py. ext.large_pages gives the first 192 MB of the arena 2 MB pages.
PLACE = {'V': 'CRT heap', 'H': 'CRT heap', 'X': 'exe data', 'K': 'kernel', 'O': 'driver / mapped'}


def places(report, tid):
    """Refill latency of one thread's loads by TLB level, demand or software prefetch, and place."""
    s = report.S
    base = report.P['arena'][0][0]
    place = np.array(['no address' if r is None else PLACE.get(r[0], 'arena') for r in report.rows], dtype=object)
    place[(place == 'arena') & (s['lin'] >= base + LARGE)] = 'arena, the rest'
    place[place == 'arena'] = 'arena, 192 MB'
    mine = (s['tid'] == tid) & s['ld'] & s['tlb1']
    total = s['tlat'][mine & s['tlb2']].sum()
    print('\n== thread %d: refill latency as a share of the walks\' (%d)' % (tid, total))
    print('%-16s %18s %18s %18s %18s' % ('', 'walk, demand', 'walk, prefetch', 'L2 hit, demand', 'L2 hit, prefetch'))
    for name in ('arena, 192 MB', 'arena, the rest', 'CRT heap', 'exe data', 'kernel', 'driver / mapped', 'no address'):
        cells = []
        for level in (s['tlb2'], ~s['tlb2']):
            for prefetch in (~s['swpf'], s['swpf']):
                m = mine & level & prefetch & (place == name)
                cells.append('%6d %9.1f%%' % (m.sum(), 100 * s['tlat'][m].sum() / total))
        print('%-16s %18s %18s %18s %18s' % (name, *cells))


def fields(path, top):
    sys.argv = ['report.py', path, '1', '0']
    import report
    s = report.S
    for tid in report.tids[:2]:
        places(report, tid)
        keep = (s['tid'] == tid) & s['ld'] & ~s['swpf'] & s['tlb2']
        total = s['tlat'][keep].sum()
        table = collections.defaultdict(lambda: [0, 0, collections.Counter()])
        for i in np.nonzero(keep)[0]:
            row = table[report.F[i]]
            row[0] += 1
            row[1] += int(s['tlat'][i])
            row[2][report.fn(i)] += 1
        print('\n== thread %d: %d loads missed both DTLB levels, refill latency %d' % (tid, keep.sum(), total))
        for name, row in sorted(table.items(), key=lambda kv: -kv[1][1])[:top]:
            reader, n = row[2].most_common(1)[0]
            print('%6d %6.2f%% %6.2f%% lat %4.0f  %s | %s %d%%' % (row[0], 100 * row[0] / keep.sum(), 100 * row[1] / total,
                                                                  row[1] / row[0], report.short(name), reader[:70], 100 * n / row[0]))


if __name__ == '__main__':
    if sys.argv[1] == 'legs':
        legs(sys.argv[2], sys.argv[3:])
    else:
        fields(sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 30)
