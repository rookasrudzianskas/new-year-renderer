#!/usr/bin/env python3
"""Build a continuous 20 s master from independently resumable 12-frame jobs."""
import argparse
import hashlib
import json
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
            if path.name.startswith("._"):
                continue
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


def validate(master):
    info = json.loads(sp.check_output([
        "ffprobe", "-v", "error", "-show_streams", "-of", "json", master
    ]))
    video, audio = info["streams"]
    for stream in (video, audio):
        if abs(float(stream["duration"]) - 20) > .0001:
            raise RuntimeError(f"Unexpected {stream['codec_type']} duration")
    if video["pix_fmt"] != "yuv420p10le" or video["codec_tag_string"] != "hvc1":
        raise RuntimeError("Unexpected video format")
    if any(video.get(key) != "bt709" for key in ("color_space", "color_transfer", "color_primaries")):
        raise RuntimeError("Incomplete Rec. 709 metadata")
    if frames(master) != N or video["avg_frame_rate"] != "24/1":
        raise RuntimeError("Expected 480 frames at 24 fps")
    if audio["channels"] != 2 or audio["sample_rate"] != "48000" or audio["codec_name"] != "aac":
        raise RuntimeError("Expected a 48 kHz stereo AAC track")
    run(["ffmpeg", "-v", "error", "-xerror", "-i", master, "-f", "null", "-"])


def encode_section(paths, dest, crf):
    listing = dest.with_suffix(".ffconcat")
    listing.write_text("ffconcat version 1.0\n" + "".join(
        f"file {path.name}\nduration {CHUNK / FPS:.6f}\n" for path in paths
    ))
    temp = dest.with_suffix(".encoding.mp4")
    run(["ffmpeg", "-y", "-v", "error", "-xerror", "-stats", "-f", "concat",
         "-safe", "1", "-i", listing, "-an", *video_args(crf), "-movflags", "+faststart", temp])
    if frames(temp) != len(paths) * CHUNK:
        raise RuntimeError("Incomplete section")
    run(["ffmpeg", "-v", "error", "-xerror", "-i", temp, "-f", "null", "-"])
    temp.replace(dest)
    print(f"Verified {dest.name}", flush=True)


def video_args(crf):
    return [
        "-vf", "settb=1/24,setpts=N,scale=flags=lanczos+accurate_rnd+full_chroma_int,format=yuv420p10le,"
        "setparams=range=tv:color_primaries=bt709:color_trc=bt709:colorspace=bt709",
        "-c:v", "libx265", "-preset", "medium", "-crf", str(crf), "-tag:v", "hvc1",
        "-x265-params", "log-level=error:keyint=48:aq-mode=2:aq-strength=0.68:psy-rd=1.56:psy-rdoq=1.25:sao=0:vbv-maxrate=35500:vbv-bufsize=48000:"
        "colorprim=bt709:transfer=bt709:colormatrix=bt709",
        "-r", str(FPS), *grade_args(),
    ]


def finish(paths, dest):
    listing = paths[0].parent / "shots.ffconcat"
    listing.write_text("ffconcat version 1.0\n" + "".join(
        f"file {path.name}\n" for path in paths
    ))
    dest.parent.mkdir(parents=True, exist_ok=True)
    temp = dest.with_suffix(".encoding.mp4")
    run([
        "ffmpeg", "-y", "-v", "warning", "-stats", "-f", "concat", "-safe", "1",
        "-i", listing, "-i", "audio/midnight.flac", "-map", "0:v", "-map", "1:a",
        "-c:v", "copy", "-tag:v", "hvc1", "-c:a", "aac", "-b:a", "320k", "-ar", "48000",
        "-movflags", "+faststart", "-t", "20", "-metadata", "title=After Midnight", temp
    ])
    validate(temp)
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
    parser.add_argument("--compact", action="store_true",
                        help="remove lossless chunks after each encoded section passes a decode test")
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
    encoded = []
    sections = (("sky", 0, 264), ("skip", 264, 360), ("lake", 360, N))
    for (name, start, end), samples in zip(sections, spp):
        if args.section not in ("all", name):
            continue
        dest = master / f"{name}-{samples}-{args.crf:g}.mp4"
        if dest.exists() and frames(dest) == end - start:
            print(f"Using {dest.name}", flush=True)
        else:
            paths = []
            for first in range(start, end, CHUNK):
                path = master / f"shot-{first:04d}-{samples}.mkv"
                render_chunk(first, args.width, samples, path)
                paths.append(path)
            encode_section(paths, dest, args.crf)
            if args.compact:
                for path in paths:
                    path.unlink()
        encoded.append(dest)
    if args.section == "all":
        finish(encoded, args.output.resolve())


if __name__ == "__main__":
    main()
