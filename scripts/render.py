#!/usr/bin/env python3
"""Build a continuous 20 s master from independently resumable 12-frame jobs."""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess as sp
import time

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "renders"
CHUNK = 12
FPS = 24
N = FPS * 20


def grade_args():
    return ["-colorspace", "bt709", "-color_trc", "bt709", "-color_primaries", "bt709", "-color_range", "tv"]


def run(argv):
    sp.run(argv, check=True, cwd=ROOT)


def frames(path):
    answer = sp.check_output([
        "ffprobe", "-v", "error", "-select_streams", "v:0", "-count_packets",
        "-show_entries", "stream=nb_read_packets", "-of", "csv=p=0", path
    ])
    return int(answer.decode().strip())


def scene_id():
    digest = hashlib.sha256()
    for folder in ("src", "shaders"):
        for path in sorted((ROOT / folder).glob("*")):
            if path.suffix in {".hpp", ".mm", ".h", ".metal"}:
                digest.update(path.read_bytes())
    return digest.hexdigest()[:10]


def render_chunk(first, width, spp, path):
    if path.exists() and frames(path) == CHUNK:
        print(f"Using {path.name}", flush=True)
        return
    if shutil.disk_usage(OUT).free < 2 * 1024**3:
        raise RuntimeError("Less than 2 GiB free. Render stopped before the next chunk.")
    temp = path.with_suffix(".partial.mkv")
    start = time.monotonic()
    with sp.Popen([
        "build/midnight", "--width", str(width), "--spp", str(spp),
        "--first", str(first), "--frames", str(CHUNK), "--fps", str(FPS)
    ], stdout=sp.PIPE, cwd=ROOT) as render:
        try:
            sp.run([
                "ffmpeg", "-y", "-v", "error", "-f", "rawvideo", "-pixel_format", "rgba64le",
                "-video_size", f"{width}x{width * 9 // 16}", "-framerate", str(FPS), "-i", "pipe:0",
                "-vf", "scale=out_color_matrix=bt709:out_range=tv:flags=accurate_rnd+full_chroma_int,format=yuv444p10le",
                "-c:v", "ffv1", "-level", "3", "-slices", "16", "-slicecrc", "1",
                *grade_args(), temp
            ], check=True, stdin=render.stdout)
        finally:
            render.stdout.close()
        if render.wait() or frames(temp) != CHUNK:
            raise RuntimeError(f"Incomplete chunk at frame {first}")
    temp.replace(path)
    print(f"Saved {path.name} in {time.monotonic() - start:.1f} s", flush=True)


def finish(paths, dest, crf):
    listing = paths[0].parent / "shots.ffconcat"
    listing.write_text("ffconcat version 1.0\n" + "".join(
        f"file {path.name}\nduration {CHUNK / FPS:.6f}\n" for path in paths
    ))
    dest.parent.mkdir(parents=True, exist_ok=True)
    temp = dest.with_suffix(".encoding.mp4")
    run([
        "ffmpeg", "-y", "-v", "warning", "-stats", "-f", "concat", "-safe", "1",
        "-i", listing, "-i", "audio/midnight.flac", "-map", "0:v", "-map", "1:a",
        "-vf", "settb=1/24,setpts=N,scale=flags=lanczos+accurate_rnd+full_chroma_int,format=yuv420p10le",
        "-c:v", "libx265", "-preset", "medium", "-crf", str(crf), "-tag:v", "hvc1",
        "-x265-params", "log-level=error:keyint=48:aq-mode=2:aq-strength=0.68:psy-rd=1.56:psy-rdoq=1.25:sao=0:vbv-maxrate=35500:vbv-bufsize=48000",
        "-r", str(FPS), *grade_args(), "-c:a", "aac", "-b:a", "320k", "-ar", "48000",
        "-movflags", "+faststart", "-t", "20", "-metadata", "title=After Midnight", temp
    ])
    if frames(temp) != N:
        raise RuntimeError("Unexpected frame count in master")
    temp.replace(dest)
    print(f"Completed {dest} ({dest.stat().st_size/1e6:.2f} MB)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--width", type=int, default=3840)
    parser.add_argument("--spp", default="64,128,160",
                        help="samples for all frames, or three counts for sky, skip and lake")
    parser.add_argument("--section", choices=["sky", "skip", "lake", "all"], default="all",
                        help="render selected frames only, or all sections and the final MP4")
    parser.add_argument("--crf", type=float, default=15)
    parser.add_argument("--output", type=Path, default=OUT / "After-Midnight.mp4")
    args = parser.parse_args()
    spp = list(map(int, args.spp.split(",")))
    if len(spp) == 1:
        spp *= 3
    if len(spp) != 3 or min(spp) < 1:
        parser.error("--spp requires one or three positive integers")
    if args.width % 32 or not 320 <= args.width <= 7680:
        parser.error("--width must be a multiple of 32 between 320 and 7680")
    run(["make", "-j2"])
    master = OUT / f"master-{args.width}-{scene_id()}"
    master.mkdir(exist_ok=True, parents=True)
    paths = []
    for first in range(0, N, CHUNK):
        index = 0 if first < 11 * FPS else (1 if first < 15 * FPS else 2)
        section = ["sky", "skip", "lake"][index]
        if args.section not in ("all", section):
            continue
        path = master / f"shot-{first:04d}-{spp[index]}.mkv"
        render_chunk(first, args.width, spp[index], path)
        paths.append(path)
    if args.section == "all":
        finish(paths, args.output.resolve(), args.crf)


if __name__ == "__main__":
    main()
