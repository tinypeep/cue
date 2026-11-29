#!/usr/bin/env python3
"""Step 6: the spoiled subtitles lined up with a track inside the film instead of its sound.

    python3 run_refs.py --corpus DIR --proto PATH [--out refs.jsonl]

The films with tracks (made by make_corpus.py): tos_faixas_mkvmerge.mkv (ASS pt, forced es, PGS en,
SRT en), tos_faixas_ffmpeg.mkv (SRT en, ASS pt), tos_faixas.mp4 (mov_text en, pt). Their
tracks come from the right subtitles, so the truth is the same as the sound's.
"""
import argparse, json, os, subprocess, tempfile
from run_corpus import starts, grade

REFS = [
    ('tos_faixas_mkvmerge.mkv', 'track:3', 'MKV (mkvmerge), SRT ingles'),
    ('tos_faixas_mkvmerge.mkv', 'track:2', 'MKV (mkvmerge), PGS ingles (imagem)'),
    ('tos_faixas_mkvmerge.mkv', 'track:0', 'MKV (mkvmerge), ASS portugues'),
    ('tos_faixas_mkvmerge.mkv', 'track:1', 'MKV (mkvmerge), forced espanhol (4 linhas)'),
    ('tos_faixas_ffmpeg.mkv', 'track:0', 'MKV (ffmpeg), SRT ingles'),
    ('tos_faixas.mp4', 'track:1', 'MP4, mov_text portugues'),
]
CASES = ['certa', 'atraso_p2_5', 'atraso_m180', 'atraso_p540', 'razao_25_23976_atraso_m3_2', 'razao_24_23976_atraso_p12_5',
         'lingua_jp_atraso_p3', 'linhas_musica_atraso_p2_5', 'corte_dois', 'corte_sem_90s',
         'outro_episodio_1', 'outro_episodio_2', 'outro_episodio_3', 'tos_legenda_do_outro_filme']

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--corpus', required=True); ap.add_argument('--proto', required=True); ap.add_argument('--out', default='refs.jsonl')
    a = ap.parse_args()
    corpus = {c['id']: c for c in json.load(open(os.path.join(a.corpus, 'corpus.json')))['cases']}
    tmp = os.path.join(tempfile.mkdtemp(), 'out.srt')
    with open(a.out, 'w') as out:
        for film, track, label in REFS:
            for cid in CASES:
                case = corpus[cid]
                for extra in ([], ['--cuts']) if cid.startswith('corte') else ([],):
                    cmd = [a.proto, os.path.join(a.corpus, 'films', film), os.path.join(a.corpus, case['sub']), '--ref', track,
                           '--dur', '734.2', '--json', '--out', tmp] + extra
                    r = subprocess.run(cmd, capture_output=True, text=True)
                    line = [l for l in r.stdout.splitlines() if l.startswith('JSON ')]
                    if not line: print('failed', film, track, cid, r.stderr[-200:]); continue
                    res = json.loads(line[0][5:])
                    res.update({'case': cid, 'expect': case['expect'], 'ref': label, 'cuts': bool(extra)})
                    res.update(grade(case, starts(tmp)))
                    out.write(json.dumps(res) + '\n')

if __name__ == '__main__':
    main()
