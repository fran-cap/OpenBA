#!/usr/bin/env python3
"""heap_ab.py -- the arms of heap_probe, interleaved (tests/bench/README.md).

    python3 tests/bench/heap_ab.py build/cmake-perf [--rounds 16] [--passes 150] [--cpu 2] [--chain 1] [--entities n]

A round runs every arm once, the next round in the reverse order (A B C .. C B A). Each run is a new process: a new
heap, new physical pages. A ratio is taken inside a round, then the median over the rounds; an interval is a
bootstrap of that median. Every arm of a layout must hand out the same blocks (offset, size, contents), else exit 1.
"""
import argparse
import random
import statistics
import subprocess
import sys

ARMS = [
    ('base, clustered', 'heap_probe_base', ['--layout', 'clustered']),
    ('branch, clustered', 'heap_probe_thp', ['--layout', 'clustered']),
    ('branch + MADV_NOHUGEPAGE, clustered', 'heap_probe_thp', ['--layout', 'clustered', '--nohuge', '1']),
    ('base, scattered', 'heap_probe_base', ['--layout', 'scattered']),
    ('branch, scattered', 'heap_probe_thp', ['--layout', 'scattered']),
]
RATIOS = [(1, 0), (2, 0), (1, 2), (3, 0), (4, 3), (4, 1)]


def run(options, arm):
    command = ['taskset', '-c', str(options.cpu), '%s/%s' % (options.build, arm[1])] + arm[2]
    command += ['--passes', str(options.passes), '--chain', str(options.chain), '--entities', str(options.entities)]
    out = subprocess.run(command, check=True, capture_output=True, text=True).stdout
    return dict(pair.split('=', 1) for pair in out.split())


def interval(values):
    rng = random.Random(1)
    medians = sorted(statistics.median(rng.choices(values, k=len(values))) for _ in range(4000))
    return medians[100], medians[3899]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('build')
    parser.add_argument('--rounds', type=int, default=16)
    parser.add_argument('--passes', type=int, default=150)
    parser.add_argument('--cpu', type=int, default=2)
    parser.add_argument('--chain', type=int, default=0, help='1: no two loads overlap')
    parser.add_argument('--entities', type=int, default=3600)
    options = parser.parse_args()

    results = [[] for _ in ARMS]
    for n in range(options.rounds):
        order = range(len(ARMS)) if n % 2 == 0 else reversed(range(len(ARMS)))
        for i in order:
            results[i].append(run(options, ARMS[i]))

    print('| arm | ns per visit, median | quartiles over runs | AnonHugePages / Rss, MB | dTLB misses per visit |')
    print('|---|---|---|---|---|')
    for arm, runs in zip(ARMS, results):
        ns = [float(r['ns']) for r in runs]
        low, _, high = statistics.quantiles(ns, n=4)
        huge = [int(r['huge_kb']) / 1024 for r in runs]
        rss = [int(r['rss_kb']) / 1024 for r in runs]
        tlb = statistics.median(float(r['dtlb_per_visit']) for r in runs)
        print('| %s | %.1f | %.1f - %.1f | %.0f - %.0f / %.0f | %s |' % (
            arm[0], statistics.median(ns), low, high, min(huge), max(huge), statistics.median(rss),
            'no counter' if tlb < 0 else '%.2f' % tlb))
    print()
    print('| ratio | median | 95% interval | rounds below 1 |')
    print('|---|---|---|---|')
    for top, bottom in RATIOS:
        ratios = [float(a['ns']) / float(b['ns']) for a, b in zip(results[top], results[bottom])]
        low, high = interval(ratios)
        print('| %s / %s | %.3f | %.3f - %.3f | %d of %d |' % (
            ARMS[top][0], ARMS[bottom][0], statistics.median(ratios), low, high,
            sum(r < 1 for r in ratios), len(ratios)))
    print()
    same = True
    for name, layout in (('clustered', (0, 1, 2)), ('scattered', (3, 4))):
        hashes = {r['hash'] for i in layout for r in results[i]}
        first = results[layout[0]][0]
        same = same and len(hashes) == 1
        print('%s: %d runs, block hashes %s; %s MB live, %s blocks, %s range(s), entity to component median %s bytes, '
              'entity to action object median %s MB' % (
                  name, sum(len(results[i]) for i in layout), ' '.join(sorted(hashes)), first['live_mb'],
                  first['blocks'], first['ranges'], first['comp_dist'], first['far_dist_mb']))
    return 0 if same else 1


if __name__ == '__main__':
    sys.exit(main())
