#!/usr/bin/env python3
"""Runs the prototype over the corpus and measures every answer against the truth, line by line.

    python3 run_corpus.py --corpus DIR --proto PATH [--strategies full,p2x60,...] [--out results.jsonl]

The films' sound is read once from DIR/pcm/<film>.raw (saved by the Windows build through
libmpv-2.dll: subsync_proto.exe FILM SUB --save-pcm), so the corpus runs in minutes; the
time of reading the sound itself is measured apart (medir.bat on a PC, the Wine runs here).

Each answer is graded by the film time it gives every line that is in the film:
  error = where the corrected line starts - where it really starts.
"good" = at least 90% of those lines within 0.5 s (a step found a few lines late still counts).
"""
import argparse, json, os, re, subprocess, sys, tempfile

TIME = r'(\d+):(\d+):(\d+)[,.](\d+)'

def starts(path):
    text = open(path, encoding='utf-8-sig', errors='replace').read().replace('\r', '')
    out = []
    for m in re.finditer(TIME + r'\s*-+>\s*' + TIME, text):
        g = [int(x) for x in m.groups()]
        out.append(g[0] * 3600 + g[1] * 60 + g[2] + g[3] / 10 ** len(m.group(4)))
    return out

STRATEGIES = {
    'full': [],
    'cortes_full': ['--cuts'],
}
for k in (2, 4, 8):
    for L in (30, 60, 90):
        STRATEGIES['p%dx%d' % (k, L)] = ['--parts', str(k), '--len', str(L)]
for k in (2, 4, 8):
    STRATEGIES['p%dx60_igual' % k] = ['--parts', str(k), '--len', '60', '--pick', 'even']
STRATEGIES['cortes_p8x60'] = ['--parts', '8', '--len', '60', '--cuts']
# the study's quick answer: 2 stretches of 60 s where the viewer is, and one near the end
for at in (0, 120, 300):
    STRATEGIES['rapida_%d' % at] = ['--near', str(at), '--parts', '2', '--len', '60', '--tail']

def grade(case, pred):
    truth = case['truth']
    errs = [p - t[0] for p, t in zip(pred, truth) if t is not None]
    if len(pred) != len(truth) or not errs:
        return {'lines': len(errs)}
    a = sorted(abs(e) for e in errs)
    q = lambda f: a[min(len(a) - 1, int(f * len(a)))]
    return {'lines': len(a), 'median': q(0.5), 'p90': q(0.9), 'within_0_2': sum(e <= 0.2 for e in a) / len(a),
            'within_0_5': sum(e <= 0.5 for e in a) / len(a), 'good': sum(e <= 0.5 for e in a) / len(a) >= 0.9}

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--corpus', required=True); ap.add_argument('--proto', required=True)
    ap.add_argument('--strategies', default=','.join(STRATEGIES)); ap.add_argument('--out', default='results.jsonl')
    ap.add_argument('--only', default=''); ap.add_argument('--extra', default='')
    a = ap.parse_args()
    corpus = json.load(open(os.path.join(a.corpus, 'corpus.json')))
    tmp = tempfile.mkdtemp()
    with open(a.out, 'w') as out:
        for case in corpus['cases']:
            if a.only and not re.search(a.only, case['id']): continue
            film = os.path.join(a.corpus, case['film'])
            pcm = os.path.join(a.corpus, 'pcm', os.path.splitext(os.path.basename(case['film']))[0] + '.raw')
            if not os.path.exists(pcm): print('no sound for', case['id'], file=sys.stderr); continue
            for name in a.strategies.split(','):
                corrected = os.path.join(tmp, 'out.srt')
                cmd = [a.proto, film, os.path.join(a.corpus, case['sub']), '--pcm', pcm, '--json', '--out', corrected] + \
                    STRATEGIES[name] + (a.extra.split() if a.extra else [])
                r = subprocess.run(cmd, capture_output=True, text=True)
                line = [l for l in r.stdout.splitlines() if l.startswith('JSON ')]
                if not line: print('failed', case['id'], name, r.stderr[-300:], file=sys.stderr); continue
                res = json.loads(line[0][5:])
                res.update({'case': case['id'], 'kind': case['kind'], 'expect': case['expect'], 'strategy': name})
                res.update(grade(case, starts(corrected)))
                out.write(json.dumps(res) + '\n'); out.flush()
            print(case['id'], 'ok', file=sys.stderr)

if __name__ == '__main__':
    main()
