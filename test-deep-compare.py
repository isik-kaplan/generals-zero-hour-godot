# Compares what next/gx/Godot/test-deep.inl prints. Used by test-deep.sh and test-deep-find.sh.
import sys
mode, a, b = sys.argv[1:4]
def samples(name):
    out = {}
    for l in open(name, errors='replace'):
        w = l.split()
        if l.startswith('deep=') and len(w) > 2: out[int(w[0][5:])] = dict(x.split('=', 1) for x in w[1:])
        elif l.startswith('frame='): out.setdefault(int(w[0][6:]), {})['EA'] = w[1]
    return out
if mode in ('lines', 'step'):
    x, y = samples(a), samples(b)
    for s in sorted(set(x) | set(y)):
        if x.get(s) == y.get(s): continue
        if mode == 'step': print(s)
        else: print('first at step', s, 'in', ' '.join(k for k in (x.get(s) or y[s]) if k != 'all' and (x.get(s) or {}).get(k) != (y.get(s) or {}).get(k)) if s in x and s in y else '(sample missing)')
        break
    sys.exit()
def values(name):
    out = {}
    for l in open(name, errors='replace'):
        w = l.rstrip('\n').split('\t')
        if len(w) >= 6: out[tuple(w[:4])] = (w[4], w[5])
    return out
x, y = values(a), values(b)
where, shown = {}, 0
for k in list(x) + [k for k in y if k not in x]:
    if x.get(k) == y.get(k): continue
    where.setdefault(k[:3], []).append(k)
print(sum(map(len, where.values())), 'different values in', len(where), 'parts')
for part, keys in where.items():
    k = keys[0]; one, two = x.get(k), y.get(k)
    print('  %s | %s | %s | value %s of %s: %s -> %s%s' % (*part, k[3], (one or two)[0], one[1][:60] if one else 'missing', two[1][:60] if two else 'missing', ' (and %d more)' % (len(keys) - 1) if len(keys) > 1 else ''))
    shown += 1
    if shown == 12: print('  ...'); break
