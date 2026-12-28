"""Validate complete eight-map tours of at least ten rounds. Report MiB separately by allocation phase."""
import argparse
import json
from pathlib import Path
import re
from statistics import median


PHASES = ('before', 'decoded', 'overlap', 'installed')
ROUTE = ('tai-tam-tuk', 'shunde', 'shunde2', 'gdut', 'zzu', 'whut', 'bloomsbury', 'yuehai', 'shunde')
STATION = re.compile(r'\[P6-MAP\] hop=(\d+)/(\d+) (\S+)\s+valid=(\d+) .*?ws=([\d.]+) private=([\d.]+) '
                     r'peak=([\d.]+) gpu=([\d.]+)MiB')
SAMPLE = re.compile(r'\[MAP-MEM\] (\d+) (\S+) (\S+) ws=([\d.]+) private=([\d.]+) peak=([\d.]+) '
                    r'commitPeak=([\d.]+) local=([-\d.]+) shared=([-\d.]+)')


def summarize(path, *, baseline=False, rounds=10):
    if not 10 <= rounds <= 100:
        raise ValueError('Expected 10 to 100 full rounds')
    stops = ROUTE * rounds
    log = Path(path).read_text(encoding='utf8', errors='replace')
    rows = STATION.findall(log)
    if len(rows) != len(stops) or log.count('[P6-MAP]') != len(rows) or log.count(
            f'[VERIFY-EIGHT-MAPS] PASS | hops={len(rows)} ') != 1:
        raise ValueError(f'Incomplete {rounds}-round tour in {path}')
    static = {}
    for i, (hop, count, name, frames, ws, private, peak, gpu) in enumerate(rows, 1):
        if (int(hop), int(count), name, int(frames)) != (i, len(rows), stops[i-1], 90):
            raise ValueError(f'Unexpected visit {i} in {path}')
        if float(gpu) <= 0 or static.setdefault(name, float(gpu)) != float(gpu):
            raise ValueError(f'Inconsistent static resource size on visit {i}')
    result = dict(peak_ws=max(float(r[6]) for r in rows), static=static)
    for key, index in [('ws', 4), ('private', 5)]:
        visits = [float(r[index]) for r in rows[len(ROUTE)-1::len(ROUTE)]]
        result[key] = dict(first=float(rows[1][index]), last=visits[-1], visits=visits,
                           rounds_2_4=median(visits[1:4]), rounds_8_10=median(visits[7:10]),
                           last_three=median(visits[-3:]))
    phases = SAMPLE.findall(log)
    if baseline and '[MAP-MEM]' not in log:
        return result
    # The first map has already been installed at startup.
    expected = [(str(i), name, phase) for i, name in enumerate(stops[1:], 2) for phase in PHASES]
    if [r[:3] for r in phases] != expected or log.count('[MAP-MEM]') != len(expected):
        raise ValueError(f'Incomplete or out-of-order transition samples in {path}')
    # Process commit and resident memory have different lifetimes. High-water
    # marks are cumulative, while the adapter query is a point sample.
    result['peak_commit'] = max(float(row[6]) for row in phases)
    result['phases'] = {}
    for i, label in enumerate(PHASES[1:]):
        stage = {}
        for key, index in [('ws', 3), ('private', 4), ('local', 7), ('shared', 8)]:
            # DXGI exposes -1 when this adapter or budget query was unavailable.
            if any(float(row[index]) < 0 for row in phases):
                stage[key] = None
                continue
            deltas = [(float(b[index])-float(a[index]), b[1], int(b[0]))
                      for a, b in zip(phases[i::4], phases[i+1::4], strict=True)]
            maximum, scene, hop = max(deltas)
            stage[key] = dict(median=round(median(d[0] for d in deltas), 1),
                              maximum=round(maximum, 1), scene=scene, hop=hop)
        result['phases'][label] = stage
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('log', type=Path)
    parser.add_argument('--baseline', type=Path)
    parser.add_argument('--rounds', type=int, default=10,
                        help='Required round count for both logs, 10 to 100')
    args = parser.parse_args()
    result = {'current': summarize(args.log, rounds=args.rounds)}
    if args.baseline:
        result['baseline'] = summarize(args.baseline, baseline=True, rounds=args.rounds)
        if result['current']['static'] != result['baseline']['static']:
            raise ValueError('Static resource sizes changed across builds')
    print(json.dumps(result, indent=2))
