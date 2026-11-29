#!/usr/bin/env python3
"""Makes src/win/shader_warm_media.h: the tiny films, song and subtitle the shader warm-up plays
(src/win/shader_warm.cpp). Needs ffmpeg with libx264, libx265 and libmp3lame. 1.4.2, 26/11.

  * film8.mp4: H.264, 8 bits, 960x540 (scaled up in any window: the engine's upscaling shaders)
  * film10.mp4: HEVC, 10 bits, 2560x1440 (scaled down: the downscaling ones, and 10-bit pictures)
  * song.mp3: 3 s of a tone with a 500x500 JPEG cover (the way most songs carry theirs)
  * song-png.mp3: the same with a PNG cover (the other usual kind: its colours reach the engine
    otherwise, and its shaders are other ones)
  * sub.srt: one line, so the subtitle's own drawing is prepared too
"""
import os, subprocess, sys, tempfile

def run(*a):
    subprocess.run(["ffmpeg", "-v", "error", "-y", *a], check=True)

def main(out):
    d = tempfile.mkdtemp()
    p = lambda n: os.path.join(d, n)
    run("-f", "lavfi", "-i", "gradients=s=960x540:r=24:d=2:speed=0.05", "-c:v", "libx264", "-pix_fmt", "yuv420p",
        "-preset", "veryslow", "-crf", "40", "-g", "48", "-an", "-map_metadata", "-1", "-fflags", "+bitexact", p("film8.mp4"))
    run("-f", "lavfi", "-i", "gradients=s=2560x1440:r=24:d=2:speed=0.05", "-c:v", "libx265", "-pix_fmt", "yuv420p10le",
        "-preset", "medium", "-crf", "40", "-x265-params", "log-level=error", "-tag:v", "hvc1", "-an", "-map_metadata", "-1",
        "-fflags", "+bitexact", p("film10.mp4"))
    run("-f", "lavfi", "-i", "gradients=s=500x500:d=1", "-frames:v", "1", "-q:v", "12", "-pix_fmt", "yuvj420p", p("cover.jpg"))
    run("-f", "lavfi", "-i", "sine=f=220:d=3", "-i", p("cover.jpg"), "-map", "0", "-map", "1", "-c:a", "libmp3lame",
        "-b:a", "32k", "-ac", "1", "-c:v", "copy", "-id3v2_version", "3", "-metadata:s:v", "comment=Cover (front)",
        "-disposition:v", "attached_pic", "-fflags", "+bitexact", p("song.mp3"))
    run("-f", "lavfi", "-i", "color=c=0x5a3c78:s=500x500:d=1", "-frames:v", "1", "-pix_fmt", "rgb24", p("cover.png"))
    run("-f", "lavfi", "-i", "sine=f=220:d=3", "-i", p("cover.png"), "-map", "0", "-map", "1", "-c:a", "libmp3lame",
        "-b:a", "32k", "-ac", "1", "-c:v", "copy", "-id3v2_version", "3", "-metadata:s:v", "comment=Cover (front)",
        "-disposition:v", "attached_pic", "-fflags", "+bitexact", p("song-png.mp3"))
    with open(p("sub.srt"), "wb") as f:
        f.write(b"1\n00:00:00,000 --> 00:01:00,000\nCue\n")
    lines = ["// Made by tools/make_shader_warm_media.py: do not edit. The media the shader warm-up plays.",
             "#pragma once", "#include <cstddef>", "", "namespace shader_warm_media {"]
    for name in ["film8.mp4", "film10.mp4", "song.mp3", "song-png.mp3", "sub.srt"]:
        data = open(p(name), "rb").read()
        ident = name.replace(".", "_").replace("-", "_")
        lines.append(f"inline constexpr unsigned char {ident}[] = {{")
        for i in range(0, len(data), 24):
            lines.append("  " + ",".join(str(b) for b in data[i:i + 24]) + ",")
        lines.append("};")
    lines += ["}  // namespace shader_warm_media", ""]
    open(out, "w").write("\n".join(lines))

if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "src/win/shader_warm_media.h")
