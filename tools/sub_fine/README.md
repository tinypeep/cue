# Ajuste fino por fala: medição fora do app

Para medir o ajuste fino (src/core/sub_fine) com o som de filmes de verdade, sem rodar o Cue.

1. No PC: `TESTAR\trazer-som.bat` (ou `Cue.exe --sub-sync saida filme legenda tracks=off mode=whole
   pcm-out=NOME.ulaw sub-out=NOME.legenda.txt`) grava o som que o Cue ouve (8 kHz, mu-law, um byte
   por amostra) e a legenda que ele usa.
2. Aqui (Linux):

       g++ -std=c++20 -O2 -o bench tools/sub_fine/bench.cpp src/core/sub_fine.cpp src/core/sub_sync.cpp \
         src/core/sub_sync_plan.cpp src/core/sub_ref.cpp third_party/libfvad/src/*.c third_party/libfvad/src/*/*.c \
         -Ithird_party/libfvad/include
       ./bench caminho/NOME 3          # a legenda certa (seed 0) e 3 bagunças fala a fala
       ./bench caminho/NOME 3 v a      # e cada fala que piorou, com a voz e as falas desenhadas

   Faz o mesmo caminho do ajudante (filme inteiro, sincronia, ajuste fino) e conta, contra a legenda
   certa, quantas falas ficaram melhores e piores. Para medir os começos (desligados no app), trocar
   `fine_pass` por `fine_tune(..., true)` no bench.
3. Filmes de teste com voz sintética: `python3 tools/sub_fine/made_up_film.py PASTA SEGUNDOS SEMENTE MUSICA_DB`
   (precisa de `espeak-ng`, `ffmpeg` e numpy); grava `film.s16` e `film.srt`, e `./bench PASTA/film 3` mede.
