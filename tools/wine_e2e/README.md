# Cue de verdade no Wine (1.4.2, 25/11)

Scripts usados nas seções 38 a 40 do ANDAMENTO (fora do repositório, na pasta da conversa):

- `env.sh`: o ambiente limpo (`DISPLAY=:99`, `LANG=C.UTF-8`, a pasta do Cue em `/home/claude/e2e/cue`).
- `mk.py`: 4 filmes sintéticos de 45 s com legenda ao lado (`films/Filme A..D`).
- `open.sh "Filme A"`: abre um filme (com o Cue aberto, vai para a janela que já existe).
- `press.sh a`: uma tecla na janela do Cue (`alt+F4` fecha; depois `xdotool keyup Alt_L`).
- `measure.sh rótulo [filme]`: o Cue na tela inicial, num filme tocando e pausado, e de volta: o
  processador (em centésimos de segundo, todos os processos do Cue) e a memória (RSS do processo
  principal, o maior entre os do Cue). Seção 41: com o `"Filme Longo"` (15 min, 720p).
- (seção 41) `run.sh` abre o Cue no ambiente limpo; `shot.sh saida.png` tira uma foto da tela do Xvfb;
  `reset.sh [base|pasta]` põe o mesmo histórico antes de cada medida (as cópias `appdata-base` e
  `appdata-pasta`, com a pasta grande na tela inicial); `cycles.sh rótulo [n]` abre e fecha um filme
  n vezes e anota a memória a cada volta (cresce sem parar = vazamento; para num teto = não);
  `folder.sh rótulo` abre o Cue com a pasta de 2000 arquivos (quando a janela pinta e quando a
  pasta chega, pelo `cue.log`); `sync.sh rótulo` aperta `a` num filme e mede o ajudante (tempo,
  processador e memória do processo `--sub-sync`).
- (seção 42) `go.sh ["Z:\caminho\filme.mp4"]` abre o Cue (com um arquivo ou na tela inicial) com
  `--log` e o som do PulseAudio; `home_shot.sh "Z:\caminho\filme.mp4"` abre o filme, fecha, abre a
  tela inicial e mostra as linhas das imagens dela no `cue.log` (a imagem preta tentada de novo).
- (seção 43) `sizer.cpp` (compile: `x86_64-w64-mingw32-g++ -O2 -static sizer.cpp -o sizer.exe -luser32`):
  arrasta a borda de cima do Cue como o Windows faz (`WM_ENTERSIZEMOVE`, um `SetWindowPos` por
  passo, `WM_EXITSIZEMOVE`). No Wine o arraste com o mouse não redimensiona (o vídeo pega o clique).
  `$W sizer.exe 178 520 40 40 300` desce a borda de 178 a 520 em 40 passos de 40 ms.
- Não rode `pkill -f Cue.exe` com o `make` rodando: ele mata o linker (`build/Cue/Cue.exe`). Os
  scripts usam `pkill -f 'Cue.exe --log'`.

Ajudante da sincronia "quebrado" de verdade: `mkdir "$APPD/sub-sync.tmp"` (uma pasta no lugar do
arquivo da resposta, como um antivírus bloqueando).

Tela 4K a 175%: `Xvfb :99 -screen 0 3840x2160x24` e `LogPixels=168` no registro do Wine.
