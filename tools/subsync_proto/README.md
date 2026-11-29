# subsync_proto · subtitle sync prototype (Cue 1.4.2 study, steps 2 to 6)

Outside the app: nothing here is built into Cue.exe. It lines a subtitle up with the speech in a
film's sound, or with a subtitle track inside the film, and says how sure it is.

- `subsync.h/.cpp`: the arithmetic (portable): SRT/ASS/WebVTT reading, the WebRTC speech
  detector (libfvad) per 10 ms, the evidence (each frame minus the 3 s around it), the FFT fit
  over every delay at once, the known frame-rate ratios, the confidence, the cuts (lines split
  where two delays explain the sound better than one by more than twice the price of a cut, then
  one delay per line by dynamic programming) and the corrected copy.
- `subref.h/.cpp`: the film's own subtitle tracks: Matroska (SRT, ASS/SSA, WebVTT, PGS) through
  its Cues index (only PGS pictures are opened), MP4/MOV tx3g through its sample table.
- `fft.h`: a small radix-2 FFT.
- `proto_main.cpp`: the command line. The sound comes from `libmpv-2.dll` with the very options
  of Cue's sound helper (`win/sound_parts.cpp`): no video, `ao=pcm`, 8 kHz mono s16, `untimed`.
- `corpus/`: `make_corpus.py` (the test corpus, from Tears of Steel), `run_corpus.py` (every
  strategy over it, graded line by line), `run_refs.py` (step 6, embedded references).
- `medir.bat`: the measurements on a real PC (see the report, `MEDICAO-SINCRONIA.md`).

Build: `bash tools/subsync_proto/build.sh [out]` (MinGW-w64 for Windows, g++ for Linux).
Run: `subsync_proto FILM SUBTITLE [options]` (the options are listed at the top of `proto_main.cpp`).

Licenses: Cue's own code here is GPL-3.0-or-later. `third_party/libfvad/` (shared with Cue since 1.4.2) is Daniel Pirch's libfvad (from
https://github.com/dpirch/libfvad, commit 532ab66), the WebRTC voice activity detector:
BSD-3-Clause, with WebRTC's patent grant (`third_party/libfvad/LICENSE`, `PATENTS`, `AUTHORS`
kept as they are). The ideas of ffsubsync (MIT) and alass (GPL-3.0) were read in their published
descriptions; no code from either is here. Tears of Steel is CC-BY 3.0 (Blender Foundation); its
soundtrack is CC-BY-ND 3.0: the corpus is made on the testing machine and never redistributed.
