#!/usr/bin/env python3
"""What two snapshots of a process's memory differ in: smaps-diff.py <smaps A> <smaps B> [rows]
Either can be /proc/<pid>/smaps of a running program, e.g. the installed shell against a state of shell-perf.sh."""
import collections, re, sys


def load(path):
    by, blocks, cur = collections.defaultdict(lambda: [0, 0, 0, 0]), collections.Counter(), None
    for line in open(path):
        m = re.match(r"^([0-9a-f]+)-([0-9a-f]+) (\S+) \S+ \S+ \d+\s*(.*)$", line)
        if m:
            cur, size = m[4] or "[anon]", (int(m[2], 16) - int(m[1], 16)) // 1024
            by[cur][3] += 1
        elif line.startswith("Rss:"):
            rss = int(line.split()[1])
            by[cur][0] += rss
            if cur == "[anon]" and rss > 250:
                blocks[size] += 1
        elif line.startswith("Pss:"):
            by[cur][1] += int(line.split()[1])
        elif line.startswith("Private_Dirty:"):
            by[cur][2] += int(line.split()[1])
    return by, blocks


a, b = load(sys.argv[1]), load(sys.argv[2])
rows = int(sys.argv[3]) if len(sys.argv) > 3 else 20
for name, (by, _) in (("A", a), ("B", b)):
    print(name, "MB:", " ".join(f"{k} {sum(v[i] for v in by.values()) / 1024:.1f}" for i, k in enumerate(("rss", "pss", "private dirty"))))
print("  B-A pss    A pss    B pss  (MB; number of mappings A, B)")
for k in sorted({*a[0], *b[0]}, key=lambda k: -abs(a[0][k][1] - b[0][k][1]))[:rows]:
    x, y = a[0][k], b[0][k]
    print(f"{(y[1] - x[1]) / 1024:9.1f}{x[1] / 1024:9.1f}{y[1] / 1024:9.1f}  {x[3]:4}{y[3]:5}  {k}")
print("anonymous blocks, KB x count: only or more often in B:", " ".join(f"{s}x{n}" for s, n in sorted((b[1] - a[1]).items(), reverse=True)))
print("                              only or more often in A:", " ".join(f"{s}x{n}" for s, n in sorted((a[1] - b[1]).items(), reverse=True)))
