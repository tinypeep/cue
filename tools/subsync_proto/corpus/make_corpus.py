#!/usr/bin/env python3
"""The subtitle sync test corpus (study section 8): from films with a subtitle known to be right,
the same subtitle spoiled in known ways, and films changed in known ways, all described in
corpus.json with the right film time of every line (the "truth").

No media is kept in the repository: this script makes everything on the machine that tests,
from the open film Tears of Steel (Blender Foundation, CC-BY 3.0, www.tearsofsteel.org; its
soundtrack (C) Joram Letwory, CC-BY-ND 3.0: used here only privately, never redistributed):

    https://download.blender.org/demo/movies/ToS/tears_of_steel_720p.mov
    https://download.blender.org/demo/movies/ToS/TOS_MUSIC+FX_NO_DIALOGUE.aif
    https://download.blender.org/demo/movies/ToS/subtitles/TOS-en.srt   (and -PT-BR, -es, -fr-orig, -de, -JP)

    python3 make_corpus.py --src DIR_WITH_THOSE --out DIR [--no-films] [--long]

Needs ffmpeg, numpy, espeak-ng (the synthetic "other film"), mkvmerge (the MKV made the way
most releases are made). --long also makes a 2-hour film (the 12 minutes ten times, stream
copy, ~3.7 GB) for time and memory only (its sound repeats, so it is not used for accuracy).
"""
import argparse, hashlib, json, os, random, re, subprocess, sys, wave
import numpy as np

SHA = {  # the files as downloaded on 23/11/2026
    'tears_of_steel_720p.mov': 'efa9062d9cdb7a338e40ad530dfdf234806743f29ae6a1a136b97ece4e588e8f',
    'TOS_MUSIC+FX_NO_DIALOGUE.aif': 'ba05dc3ae9f869170819ef9f74401e6c01ccc4afa9e8c926a076bea7b29741e0',
    'TOS-en.srt': 'ce9578f6fe098a5821045a38884b229160f9e7ba27890448a92f5be330c6e6fe',
    'TOS-PT-BR.srt': '4d1edfdb5c370297701efb29e8296137ba766a8f61af3625bc09fca188a1fdad',
    'TOS-es.srt': 'b1936989cf42eda28988ec9120a80b7303562ea6429e49441160ba688da39a5c',
    'TOS-fr-orig.srt': '94cc887d34c83ee909dfe141edaccc2afc1ae8c23c7929b60e2f73905968c708',
    'TOS-de.srt': '666685daa9064a5a59144e47bddd2d570bbdda199df6e4e39f3273e479ab1f4b',
    'TOS-JP.srt': 'dae49f0d9231c93a3ca02f02ab08023a4e5379aa8dfa9e22f78bc40d8754ad74',
}
FILM_SECONDS = 734.17
FF = ['ffmpeg', '-nostdin', '-hide_banner', '-loglevel', 'error', '-y']

# ── subtitles ──────────────────────────────────────────────────────
TIME = r'(\d+):(\d+):(\d+)[,.](\d+)'
def read_srt(path):
    text = open(path, encoding='utf-8-sig', errors='replace').read().replace('\r', '')
    cues = []
    for block in re.split(r'\n\s*\n', text):
        lines = [l for l in block.split('\n') if l.strip()]
        for i, l in enumerate(lines):
            m = re.match(TIME + r'\s*-+>\s*' + TIME, l.strip())
            if m:
                g = [int(x) for x in m.groups()]
                a = g[0] * 3600 + g[1] * 60 + g[2] + g[3] / 10 ** len(m.group(4))
                b = g[4] * 3600 + g[5] * 60 + g[6] + g[7] / 10 ** len(m.group(8))
                cues.append([a, b, '\n'.join(lines[i + 1:])])
                break
    return cues

def fmt(t):
    t = max(0.0, t); ms = int(round(t * 1000))
    return '%02d:%02d:%02d,%03d' % (ms // 3600000, ms // 60000 % 60, ms // 1000 % 60, ms % 1000)

def write_srt(path, cues):
    with open(path, 'w', encoding='utf-8', newline='\r\n') as f:
        for i, (a, b, t) in enumerate(cues):
            f.write('%d\n%s --> %s\n%s\n\n' % (i + 1, fmt(a), fmt(b), t))

def sha(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''): h.update(chunk)
    return h.hexdigest()

# A spoiled subtitle: each line keeps the film time it really belongs at (its truth), or None
# for a line that is not in the film at all.
def spoil(truth, fn):
    out = []
    for i, (a, b, t) in enumerate(truth):
        r = fn(i, a, b, t)
        if r is not None: out.append(r)
    out.sort(key=lambda c: c[0])
    return out

def case_sub(cases, subdir, sid, cues, film, kind, expect, note, true_lines=None):
    cues = [c for c in cues if c[0] >= 0]  # (a real file has no line before 0:00: those are lost)
    path = os.path.join(subdir, sid + '.srt')
    write_srt(path, [(a, b, t) for a, b, t, _ in cues])
    cases.append({'id': sid, 'film': film, 'sub': 'subs/' + sid + '.srt', 'kind': kind, 'expect': expect, 'note': note,
                  'truth': [None if tr is None else [round(tr[0], 3), round(tr[1], 3)] for _, _, _, tr in cues]})

# ── sound ──────────────────────────────────────────────────────────
def pcm48(path, seconds=None):
    cmd = FF + ['-i', path, '-vn', '-ac', '2', '-ar', '48000', '-f', 's16le', '-']
    raw = subprocess.run(cmd, capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.int16).reshape(-1, 2).astype(np.float32)

def write_wav(path, x):
    x = np.clip(x, -32768, 32767).astype(np.int16)
    with wave.open(path, 'wb') as w:
        w.setnchannels(x.shape[1] if x.ndim == 2 else 1); w.setsampwidth(2); w.setframerate(48000)
        w.writeframes(x.tobytes())

def align(mix, mfx):
    """Where the music-only track sits in the film's mix (samples at 48 kHz) and its level."""
    from scipy.signal import fftconvolve
    a = mix[:48000 * 120, 0]; b = mfx[:48000 * 120, 0]
    c = fftconvolve(a, b[::-1], mode='full'); lag = int(np.argmax(c)) - (len(b) - 1)
    m = np.zeros_like(mix)
    if lag >= 0: n = min(len(mix) - lag, len(mfx)); m[lag:lag + n] = mfx[:n]
    else: n = min(len(mix), len(mfx) + lag); m[:n] = mfx[-lag:-lag + n]
    g = float(np.sum(mix * m) / max(1.0, np.sum(m * m)))
    return m, g, lag

def mux(out, wav, video_src=None, seconds=None, extra=()):
    """A small film: a light video (the real picture, smaller, or black) and the sound given."""
    if video_src:
        cmd = FF + ['-i', video_src, '-i', wav, '-map', '0:v', '-map', '1:a', '-vf', 'scale=320:-2', '-c:v', 'libx264',
                    '-preset', 'ultrafast', '-crf', '35', '-c:a', 'aac', '-b:a', '160k', '-shortest', *extra, out]
    else:
        cmd = FF + ['-f', 'lavfi', '-i', 'color=c=black:s=320x136:r=24', '-i', wav, '-map', '0:v', '-map', '1:a',
                    '-c:v', 'libx264', '-preset', 'ultrafast', '-crf', '35', '-c:a', 'aac', '-b:a', '160k', '-shortest', *extra, out]
    subprocess.run(cmd, check=True)

# ── PGS (Blu-ray picture subtitles): a small valid stream, one tiny picture per line ──
def sup_for(cues, path):
    def seg(kind, payload, pts):
        p = int(round(pts * 90000)) & 0xFFFFFFFF
        return b'PG' + p.to_bytes(4, 'big') + p.to_bytes(4, 'big') + bytes([kind]) + len(payload).to_bytes(2, 'big') + payload
    w, h = 64, 16
    rle = b''
    for _ in range(h): rle += bytes([1]) * w + b'\x00\x00'  # every pixel colour 1, then end of line
    out = b''
    for n, (a, b) in enumerate(cues):
        comp = n * 2
        pcs = (1920).to_bytes(2, 'big') + (1080).to_bytes(2, 'big') + b'\x10' + comp.to_bytes(2, 'big') + b'\x80\x00\x00' + b'\x01' \
            + (0).to_bytes(2, 'big') + b'\x00' + b'\x00' + (928).to_bytes(2, 'big') + (1000).to_bytes(2, 'big')
        wds = b'\x01' + b'\x00' + (928).to_bytes(2, 'big') + (1000).to_bytes(2, 'big') + w.to_bytes(2, 'big') + h.to_bytes(2, 'big')
        pds = b'\x00\x00' + b'\x01' + bytes([235, 128, 128, 255])
        data = w.to_bytes(2, 'big') + h.to_bytes(2, 'big') + rle
        ods = (0).to_bytes(2, 'big') + b'\x00' + b'\xc0' + (len(data) + 0).to_bytes(3, 'big') + data
        out += seg(0x16, pcs, a) + seg(0x17, wds, a) + seg(0x14, pds, a) + seg(0x15, ods, a) + seg(0x80, b'', a)
        clear = (1920).to_bytes(2, 'big') + (1080).to_bytes(2, 'big') + b'\x10' + (comp + 1).to_bytes(2, 'big') + b'\x00\x00\x00' + b'\x00'
        out += seg(0x16, clear, b) + seg(0x17, wds, b) + seg(0x80, b'', b)
    open(path, 'wb').write(out)

# ── the synthetic other film (Portuguese speech, made with espeak-ng) ──
SENTENCES = [
    'Bom dia, chegou cedo hoje.', 'A estrada estava vazia quando saimos.', 'Voce lembra onde deixou a chave?',
    'Ninguem viu o carro passar.', 'Precisamos falar com o diretor antes da reuniao.', 'O trem atrasou de novo.',
    'Eu nao acredito que voce fez isso.', 'Vamos tentar mais uma vez.', 'Ela disse que voltaria amanha.',
    'A luz da cozinha ficou acesa a noite toda.', 'Quanto tempo ainda falta?', 'Ouvi um barulho la fora.',
    'Ja passa da meia noite.', 'Traga o mapa e a lanterna.', 'O rio subiu muito depois da chuva.',
    'Pode deixar comigo.', 'Isso nao estava no plano.', 'Olha so quem apareceu.', 'Fecha a porta, por favor.',
    'A gente se ve no domingo.', 'Ele trabalha naquela loja ha dez anos.', 'Nao sei o que dizer.',
    'O telefone tocou tres vezes.', 'Siga reto ate a praca.', 'Amanha vai fazer frio.', 'Voce ainda tem aquela foto?',
]
def synth_film(out_wav, out_srt, seconds=360, seed=7):
    rng = random.Random(seed)
    sr = 48000
    total = np.zeros(int(seconds * sr), np.float32)
    # background: pink-ish noise and slow chords (a film's room and score)
    noise = np.cumsum(np.random.default_rng(seed).normal(0, 1, len(total))).astype(np.float32)
    noise -= np.convolve(noise, np.ones(4800) / 4800, mode='same')
    total += 300 * noise / (np.std(noise) + 1e-6)
    t = np.arange(len(total)) / sr
    for f in (110, 165, 220, 277):
        total += 600 * np.sin(2 * np.pi * f * t) * (0.5 + 0.5 * np.sin(2 * np.pi * t / 23 + f))
    cues, at = [], 4.0
    while at < seconds - 8:
        s = rng.choice(SENTENCES)
        tmp = '/tmp/_say.wav'
        subprocess.run(['espeak-ng', '-v', 'pt-br', '-s', str(rng.randint(140, 185)), '-w', tmp, s], check=True)
        raw = subprocess.run(FF + ['-i', tmp, '-ar', str(sr), '-ac', '1', '-f', 's16le', '-'], capture_output=True, check=True).stdout
        v = np.frombuffer(raw, np.int16).astype(np.float32)
        # trim espeak's silence so the line starts where the voice does
        e = np.abs(v) > 300; idx = np.nonzero(e)[0]
        v = v[idx[0]:idx[-1] + 1] if len(idx) else v
        n = min(len(v), len(total) - int(at * sr))
        total[int(at * sr):int(at * sr) + n] += 1.6 * v[:n]
        d = n / sr
        cues.append([at - 0.15, at + d + 0.25, s])  # (a little lead in and hang time, as subtitlers do)
        at += d + rng.uniform(0.6, 9.0)
    write_wav(out_wav, np.stack([total, total], 1))
    write_srt(out_srt, cues)
    return cues

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--src', required=True); ap.add_argument('--out', required=True)
    ap.add_argument('--no-films', action='store_true'); ap.add_argument('--long', action='store_true')
    a = ap.parse_args()
    for name, h in SHA.items():
        p = os.path.join(a.src, name)
        if not os.path.exists(p): sys.exit('missing ' + p)
        if sha(p) != h: sys.exit('not the expected file: ' + p)
    os.makedirs(os.path.join(a.out, 'subs'), exist_ok=True); os.makedirs(os.path.join(a.out, 'films'), exist_ok=True)
    subdir = os.path.join(a.out, 'subs'); films = os.path.join(a.out, 'films')
    src_film = os.path.join(a.src, 'tears_of_steel_720p.mov')
    en = read_srt(os.path.join(a.src, 'TOS-en.srt'))
    T = [(c[0], c[1]) for c in en]
    cases = []
    FILM = 'films/tos.mov'
    if not a.no_films and not os.path.exists(os.path.join(films, 'tos.mov')):
        os.link(src_film, os.path.join(films, 'tos.mov')) if os.stat(a.src).st_dev == os.stat(films).st_dev else \
            subprocess.run(['cp', src_film, os.path.join(films, 'tos.mov')], check=True)

    def keep(i, x, y, txt, f):  # a line moved by f, remembering where it belongs
        p, q = f(x), f(y)
        return (p, q, txt, (x, y))

    # ── positives: the right subtitle moved in known ways ──
    case_sub(cases, subdir, 'certa', spoil(en, lambda i, x, y, t: (x, y, t, (x, y))), FILM, 'certa', 'apply', 'a legenda oficial, sem mexer')
    for d in (0.4, -1.5, 2.5, -7, 45, -180, 540):
        sid = 'atraso_%+g' % d
        case_sub(cases, subdir, sid.replace('+', 'p').replace('-', 'm').replace('.', '_'),
                 spoil(en, lambda i, x, y, t, d=d: keep(i, x, y, t, lambda u: u + d)), FILM, 'atraso', 'apply', 'atraso fixo de %+g s' % d)
    for name, k in (('25_23976', 25 / 23.976), ('23976_25', 23.976 / 25), ('24_23976', 24 / 23.976), ('1001', 1.001)):
        case_sub(cases, subdir, 'razao_' + name, spoil(en, lambda i, x, y, t, k=k: keep(i, x, y, t, lambda u: u * k)), FILM,
                 'escorregamento', 'apply', 'tempos x %s' % name.replace('_', '/'))
        for d in (-3.2, 12.5):
            sid = 'razao_%s_atraso_%s' % (name, ('%+g' % d).replace('+', 'p').replace('-', 'm').replace('.', '_'))
            case_sub(cases, subdir, sid, spoil(en, lambda i, x, y, t, k=k, d=d: keep(i, x, y, t, lambda u: u * k + d)), FILM,
                     'escorregamento+atraso', 'apply', 'tempos x %s e %+g s' % (name.replace('_', '/'), d))
    # cuts (the subtitle of another version of the film)
    case_sub(cases, subdir, 'corte_sem_90s',
             spoil(en, lambda i, x, y, t: None if 300 <= x < 390 else keep(i, x, y, t, lambda u: u - 90 if x >= 390 else u)), FILM,
             'corte', 'apply', 'legenda de uma versao sem 90 s (5:00 a 6:30): as linhas depois precisam de +90 s')
    recap = [c for c in en if 316 <= c[0] < 330]  # "Look Celia... we have to follow our passions" again, as a recap
    cues = spoil(en, lambda i, x, y, t: keep(i, x, y, t, lambda u: u + 30))
    for j, (x, y, t) in enumerate(recap): cues.append((2 + (x - 316), 2 + (y - 316), t, None))
    cues.sort(key=lambda c: c[0])
    case_sub(cases, subdir, 'corte_anteriormente_30s', cues, FILM, 'corte', 'apply',
             'legenda com 30 s de "anteriormente" no comeco (linhas que nao estao no filme): -30 s')
    case_sub(cases, subdir, 'corte_dois',
             spoil(en, lambda i, x, y, t: None if (200 <= x < 230 or 500 <= x < 560) else
                   keep(i, x, y, t, lambda u: u - (30 if x >= 230 else 0) - (60 if x >= 560 else 0))), FILM, 'corte', 'apply',
             'dois cortes: 30 s em 3:20 e 60 s em 8:20')
    k = 25 / 23.976
    case_sub(cases, subdir, 'corte_com_razao',
             spoil(en, lambda i, x, y, t: None if 300 <= x < 390 else keep(i, x, y, t, lambda u: (u - 90 if x >= 390 else u) * k)), FILM,
             'corte+escorregamento', 'apply', 'sem 90 s e tempos x 25/23,976')
    # other languages of the same release: same times, other words (the method does not read words)
    for lang in ('PT-BR', 'es', 'fr-orig', 'de', 'JP'):
        other = read_srt(os.path.join(a.src, 'TOS-%s.srt' % lang))
        case_sub(cases, subdir, 'lingua_%s_atraso_p3' % lang.lower().replace('-', '_'),
                 [(x + 3, y + 3, t, (x, y)) for x, y, t in other], FILM, 'outra lingua', 'apply',
                 'legenda oficial em %s, atrasada 3 s' % lang)
    # non-speech lines: [music] and notes in the scenes without dialogue, plus a delay
    cues = spoil(en, lambda i, x, y, t: keep(i, x, y, t, lambda u: u + 2.5))
    for s in list(range(64, 115, 5)) + list(range(140, 185, 6)) + list(range(452, 500, 6)):
        cues.append((s + 2.5, s + 5.5, random.Random(s).choice(['[musica]', '♪ la la la ♪', '(explosao)', '[MUSICA TENSA]']), None))
    cues.sort(key=lambda c: c[0])
    case_sub(cases, subdir, 'linhas_musica_atraso_p2_5', cues, FILM, 'linhas que nao sao fala', 'apply',
             '+2,5 s e 26 linhas [musica], notas e (efeitos) onde nao ha fala')
    # ── negatives: must never be applied ──
    def shuffled(seed, src):
        rng = random.Random(seed)
        durs = [y - x for x, y, _ in src]; gaps = [src[0][0]] + [src[i + 1][0] - src[i][1] for i in range(len(src) - 1)]
        rng.shuffle(durs); rng.shuffle(gaps)
        at, cues = 0.0, []
        for d, g in zip(durs, gaps):
            at += max(0.2, g); cues.append((at, at + d, 'linha embaralhada', None)); at += d
        return cues
    # many more of them, on every film with speech (the threshold of step 4 needs a crowd)
    for seed in range(4, 44):
        film = [FILM, 'films/tos_musica_mais_6db.mkv', 'films/tos_musica_mais_12db.mkv', 'films/outro_filme.mkv'][seed % 4]
        case_sub(cases, subdir, 'neg_embaralhada_%02d' % seed, shuffled(seed, en), film, 'negativo', 'refuse',
                 'legenda certa embaralhada (semente %d) em %s' % (seed, film))
    for seed in (1, 2, 3):
        rng = random.Random(seed)
        durs = [y - x for x, y, _ in en]; gaps = [en[0][0]] + [en[i + 1][0] - en[i][1] for i in range(len(en) - 1)]
        rng.shuffle(durs); rng.shuffle(gaps)
        at, cues = 0.0, []
        for d, g in zip(durs, gaps):
            at += max(0.2, g); cues.append((at, at + d, 'linha embaralhada', None)); at += d
        case_sub(cases, subdir, 'outro_episodio_%d' % seed, cues, FILM, 'negativo', 'refuse',
                 'mesmas duracoes e intervalos da legenda certa, embaralhados (como outro episodio da serie)')
    forced = [c for c in en if c[2].startswith('"') or 'Memory' in c[2]][:5]
    case_sub(cases, subdir, 'forced_poucas_linhas', [(x + 4, y + 4, t, (x, y)) for x, y, t in forced], FILM, 'forced', 'refuse_or_apply',
             'so %d linhas (como uma legenda "forced"), +4 s: pode recusar; se aplicar, tem que acertar' % len(forced))

    if not a.no_films:
        mix = pcm48(src_film); mfx = pcm48(os.path.join(a.src, 'TOS_MUSIC+FX_NO_DIALOGUE.aif'))
        mfx_al, g, lag = align(mix, mfx)
        print('music track at %+d samples, level %.3f' % (lag, g))
        wav = '/tmp/_corpus.wav'
        # more music: the film's own score and effects added on top (+6 dB and +12 dB over the mix's)
        for name, extra in (('musica_mais_6db', 1.0), ('musica_mais_12db', 3.0)):
            out = os.path.join(films, 'tos_%s.mkv' % name)
            if not os.path.exists(out):
                write_wav(wav, (mix + extra * g * mfx_al) / (1 + extra * 0.55)); mux(out, wav, src_film)
        # no speech at all: the score and effects only (Tears of Steel without its dialogue)
        out = os.path.join(films, 'tos_sem_fala.mkv')
        if not os.path.exists(out): write_wav(wav, g * mfx_al); mux(out, wav, src_film)
        # a scene cut from the film (5:00 to 6:30): the right subtitle has 90 s too many from there
        out = os.path.join(films, 'tos_cena_cortada.mkv')
        if not os.path.exists(out):
            s = 48000
            write_wav(wav, np.concatenate([mix[:300 * s], mix[390 * s:]]))
            mux(out, wav, None)
        # 30 s of "previously" put in front (a bit of the film itself, with speech)
        out = os.path.join(films, 'tos_com_anteriormente.mkv')
        if not os.path.exists(out):
            s = 48000
            write_wav(wav, np.concatenate([mix[316 * s:346 * s], mix])); mux(out, wav, None)
        # the synthetic other film
        out = os.path.join(films, 'outro_filme.mkv')
        syn = synth_film(wav, os.path.join(subdir, 'outro_filme_certa.srt'))
        if not os.path.exists(out): mux(out, wav, None)
        # ── embedded tracks ──
        sup = '/tmp/_en.sup'; sup_for(T, sup)
        ptbr = read_srt(os.path.join(a.src, 'TOS-PT-BR.srt')); write_srt('/tmp/_pt.srt', ptbr)
        subprocess.run(FF + ['-i', '/tmp/_pt.srt', '/tmp/_pt.ass'], check=True)
        write_srt('/tmp/_en.srt', en)
        write_srt('/tmp/_forced.srt', [(c[0], c[1], c[2]) for c in forced])
        out = os.path.join(films, 'tos_faixas_mkvmerge.mkv')
        if not os.path.exists(out):
            subprocess.run(['mkvmerge', '-q', '-o', out, src_film,
                            '--language', '0:por', '--track-name', '0:Portugues (ASS)', '/tmp/_pt.ass',
                            '--language', '0:spa', '--forced-display-flag', '0:1', '--track-name', '0:Espanol forced', '/tmp/_forced.srt',
                            '--language', '0:eng', '--track-name', '0:English PGS', sup,
                            '--language', '0:eng', '--track-name', '0:English', '/tmp/_en.srt'], check=True)
        out = os.path.join(films, 'tos_faixas_ffmpeg.mkv')
        if not os.path.exists(out):
            subprocess.run(FF + ['-i', src_film, '-i', '/tmp/_en.srt', '-i', '/tmp/_pt.ass', '-map', '0', '-map', '1', '-map', '2',
                                 '-c', 'copy', '-metadata:s:s:0', 'language=eng', '-metadata:s:s:1', 'language=por', out], check=True)
        out = os.path.join(films, 'tos_faixas.mp4')
        if not os.path.exists(out):
            subprocess.run(FF + ['-i', src_film, '-i', '/tmp/_en.srt', '-i', '/tmp/_pt.srt', '-map', '0', '-map', '1', '-map', '2',
                                 '-c', 'copy', '-c:s', 'mov_text', '-metadata:s:s:0', 'language=eng', '-metadata:s:s:1', 'language=por', out], check=True)
        if a.long:
            out = os.path.join(films, 'tos_2h.mkv')
            if not os.path.exists(out):
                open('/tmp/_list.txt', 'w').write(''.join("file '%s'\n" % os.path.abspath(src_film) for _ in range(10)))
                subprocess.run(FF + ['-f', 'concat', '-safe', '0', '-i', '/tmp/_list.txt', '-c', 'copy', out], check=True)
                write_srt(os.path.join(subdir, 'tos_2h_certa.srt'),
                          [(x + k * FILM_SECONDS, y + k * FILM_SECONDS, t) for k in range(10) for x, y, t in en])

    # film-side cases
    case_sub(cases, subdir, 'certa_musica_mais_6db_atraso_p2_5', spoil(en, lambda i, x, y, t: keep(i, x, y, t, lambda u: u + 2.5)),
             'films/tos_musica_mais_6db.mkv', 'muita musica', 'apply', 'musica e efeitos 6 dB mais altos, +2,5 s')
    case_sub(cases, subdir, 'certa_musica_mais_12db_atraso_p2_5', spoil(en, lambda i, x, y, t: keep(i, x, y, t, lambda u: u + 2.5)),
             'films/tos_musica_mais_12db.mkv', 'muita musica', 'apply', 'musica e efeitos 12 dB mais altos, +2,5 s')
    case_sub(cases, subdir, 'filme_sem_fala', spoil(en, lambda i, x, y, t: (x + 2.5, y + 2.5, t, None)),
             'films/tos_sem_fala.mkv', 'negativo', 'refuse', 'o filme sem as falas (so musica e efeitos)')
    case_sub(cases, subdir, 'filme_cena_cortada',
             spoil(en, lambda i, x, y, t: (x, y, t, None if 300 <= x < 390 else ((x - 90, y - 90) if x >= 390 else (x, y)))),
             'films/tos_cena_cortada.mkv', 'corte (no video)', 'apply', 'o filme sem 5:00 a 6:30; a legenda certa do original')
    case_sub(cases, subdir, 'filme_com_anteriormente',
             spoil(en, lambda i, x, y, t: (x, y, t, (x + 30, y + 30))), 'films/tos_com_anteriormente.mkv', 'corte (no video)', 'apply',
             '30 s a mais no comeco do filme')
    syn = read_srt(os.path.join(subdir, 'outro_filme_certa.srt')) if os.path.exists(os.path.join(subdir, 'outro_filme_certa.srt')) else []
    if syn:
        case_sub(cases, subdir, 'outro_filme_atraso_m4', [(x - 4, y - 4, t, (x, y)) for x, y, t in syn], 'films/outro_filme.mkv',
                 'outro filme (sintetico, fala em portugues)', 'apply', 'fala sintetica em portugues com fundo, -4 s')
        case_sub(cases, subdir, 'outro_filme_legenda_do_tos', [(x, y, t, None) for x, y, t in en], 'films/outro_filme.mkv',
                 'negativo', 'refuse', 'a legenda do Tears of Steel no outro filme')
        case_sub(cases, subdir, 'tos_legenda_do_outro_filme', [(x, y, t, None) for x, y, t in syn], FILM, 'negativo', 'refuse',
                 'a legenda do outro filme no Tears of Steel')
    json.dump({'about': __doc__.strip().split('\n')[0], 'film_seconds': FILM_SECONDS, 'sources': SHA,
               'cases': cases}, open(os.path.join(a.out, 'corpus.json'), 'w'), indent=1, ensure_ascii=False)
    print('%d cases in %s' % (len(cases), os.path.join(a.out, 'corpus.json')))

if __name__ == '__main__':
    main()
