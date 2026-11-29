# A made-up film for the fine pass: espeak voices (several), lines of one or two sentences,
# sometimes one sentence split over two subtitle lines (the voice goes on), gaps from 0.1 s
# (one speaker answers the other) to several seconds, under noise and music at a given level.
# Writes film.s16 (8 kHz mono), film.srt (subtitler's times: voice -0.1 / +0.25 s) and voice.json.
import json, random, subprocess, sys, numpy as np
out, seconds, seed, music_db = sys.argv[1], float(sys.argv[2]), int(sys.argv[3]), float(sys.argv[4])
rng = random.Random(seed); sr = 8000
VOICES = ['pt-br', 'pt-br+f3', 'en-us', 'en-us+f2', 'es', 'en-gb+m3', 'fr+f4', 'de']
S = ['Bom dia, chegou cedo hoje.', 'A estrada estava vazia quando saimos.', 'Voce lembra onde deixou a chave?',
     'Ninguem viu o carro passar.', 'Precisamos falar com o diretor antes da reuniao.', 'O trem atrasou de novo.',
     'Eu nao acredito que voce fez isso.', 'Vamos tentar mais uma vez.', 'Ela disse que voltaria amanha.',
     'Nao.', 'Sim.', 'Quanto tempo ainda falta?', 'Ouvi um barulho la fora.', 'Ja passa da meia noite.',
     'Here is where we will start.', 'Did you know Rhonda and Laura worked in the same place?', 'No.',
     'The perfume counter at my father\'s department store.', 'Okay, okay, I hear you.', 'What?',
     'I told you, I never saw him again after that night.', 'Wait. Listen to me.', 'Right.',
     'Pode deixar comigo, eu resolvo isso amanha cedo.', 'Olha so quem apareceu.', 'Fecha a porta, por favor.']
def say(text, voice, speed):
    raw = subprocess.run(['espeak-ng', '-v', voice, '-s', str(speed), '--stdout', text], capture_output=True, check=True).stdout
    p = subprocess.run(['ffmpeg', '-v', 'quiet', '-i', '-', '-ar', str(sr), '-ac', '1', '-f', 's16le', '-'], input=raw, capture_output=True, check=True).stdout
    v = np.frombuffer(p, np.int16).astype(np.float32)
    idx = np.nonzero(np.abs(v) > 300)[0]
    return v[idx[0]:idx[-1] + 1] if len(idx) else v
N = int(seconds * sr)
total = np.zeros(N, np.float32)
g = np.random.default_rng(seed)
noise = np.cumsum(g.normal(0, 1, N)).astype(np.float32); noise -= np.convolve(noise, np.ones(400) / 400, mode='same')
total += 200 * noise / (np.std(noise) + 1e-6)
t = np.arange(N) / sr
music = np.zeros(N, np.float32)
for f in (110, 165, 220, 277, 330, 440):
    music += np.sin(2 * np.pi * f * t) * (0.5 + 0.5 * np.sin(2 * np.pi * t / 7 + f))
beat = (np.sin(2 * np.pi * 2 * t) > 0.95).astype(np.float32) * g.normal(0, 1, N)
music = music / np.max(np.abs(music)) + 0.5 * beat
total += 1500 * (10 ** (music_db / 20)) * music.astype(np.float32)
lines, at = [], 3.0
while at < seconds - 10:
    voice = rng.choice(VOICES); speed = rng.randint(140, 190)
    if rng.random() < 0.15:  # one sentence, two subtitle lines, the voice going on
        a, b = rng.choice(S), rng.choice(S)
        v1 = say(a + ',', voice, speed); v2 = say(b, voice, speed)
        gap = rng.uniform(0.05, 0.25)
        parts = [(v1, at), (v2, at + len(v1) / sr + gap)]
        texts = [a, b]
    else:
        txt = rng.choice(S) if rng.random() < 0.7 else rng.choice(S) + ' ' + rng.choice(S)
        v = say(txt, voice, speed); parts = [(v, at)]; texts = [txt]
    for (v, s), tx in zip(parts, texts):
        i = int(s * sr); n = min(len(v), N - i)
        total[i:i + n] += 1.4 * v[:n]
        lines.append({'voice_start': s, 'voice_end': s + n / sr, 'text': tx})
    end = lines[-1]['voice_end']
    r = rng.random()
    at = end + (rng.uniform(0.12, 0.6) if r < 0.35 else rng.uniform(0.6, 3) if r < 0.85 else rng.uniform(3, 12))
pcm = np.clip(total, -32767, 32767).astype(np.int16)
pcm.tofile(out + '/film.s16')
def fmt(x):
    ms = int(round(max(0, x) * 1000)); return '%02d:%02d:%02d,%03d' % (ms // 3600000, ms // 60000 % 60, ms // 1000 % 60, ms % 1000)
with open(out + '/film.srt', 'w') as f:
    for k, l in enumerate(lines):
        s = l['voice_start'] - 0.1; e = l['voice_end'] + 0.25
        if k + 1 < len(lines): e = min(e, lines[k + 1]['voice_start'] - 0.1 - 0.04)
        if k > 0: s = max(s, prev_e + 0.04)
        e = max(e, s + 0.5); prev_e = e
        l['sub_start'] = s; l['sub_end'] = e
        f.write('%d\n%s --> %s\n%s\n\n' % (k + 1, fmt(s), fmt(e), l['text']))
json.dump(lines, open(out + '/voice.json', 'w'))
print(len(lines), 'lines')
