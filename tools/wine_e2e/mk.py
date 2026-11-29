import sys, subprocess
sys.path.insert(0, '/home/claude/cue/tools/subsync_proto/corpus')
import make_corpus as mc
for i, name in enumerate(['Filme A', 'Filme B', 'Filme C', 'Filme D']):
    wav = f'/tmp/{i}.wav'; srt = f'films/{name}.srt'
    r = mc.synth_film(wav, srt, seconds=45, seed=11 + i)
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'lavfi', '-i', f'color=c=0x{30+i*40:02x}4060:s=640x360:r=24', '-i', wav,
                    '-shortest', '-c:v', 'libx264', '-preset', 'veryfast', '-c:a', 'aac', f'films/{name}.mkv'], check=True)
print('ok')
