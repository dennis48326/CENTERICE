"""syncdiff.py <dump A> <dump B>: where two memory dumps of the sync test (NHL_SYNC_DUMP) differ, as ranges with their first words"""
import sys, numpy as np
a, b = (np.fromfile(p, '<u4') for p in sys.argv[1:3]); d = np.flatnonzero(a != b)
print(len(d), 'words of', len(a), 'differ')
gap = int(sys.argv[3], 0) // 4 if len(sys.argv) > 3 else 16
v = lambda w: w * 4 + (0x7C000000 if w >= 0x1000000 else 0)     # (the second 64 MB are 0x80000000 on)
if len(d):
    for r in np.split(d, np.flatnonzero(np.diff(d) > gap) + 1)[:int(sys.argv[4]) if len(sys.argv) > 4 else 120]:
        i = r[0]; f = lambda x: '%08X(%.4g)' % (x[i], x[i:i+1].view('<f4')[0])
        print('%08X..%08X %5d  %s | %s' % (v(i), v(r[-1]) + 4, len(r), f(a), f(b)))
