# After Midnight

One shot on New Year’s Eve. A twenty-second film made with a custom C++20 and Metal renderer on Apple silicon.

[Download the 4K film](https://raw.githubusercontent.com/rookasrudzianskas/new-year-renderer/master/film/After-Midnight.mp4) · 88.4 MB · 10-bit HEVC · 24 fps · 48 kHz stereo

![Gold sparks spread across a night sky as a white chrysanthemum opens on the left](film/frame-0027.jpg)

## Render the film

The renderer runs on a Mac with Metal 3.1, Xcode with the Metal toolchain, Python 3, FFmpeg and FFprobe. The FFmpeg build needs libx264 for the preview and libx265 for the master. The program runs offscreen.

For a quick 720p cut with sound, run

```sh
./scripts/preview.sh
```

For the 3840 × 2160 master, run

```sh
caffeinate -i python3 scripts/render.py --spp 192,384,512
```

The result is `renders/After-Midnight.mp4`, a 24 fps, 10-bit HEVC film with 48 kHz stereo AAC. The three sample counts match the production render. More samples resolve the fast motion and fine reflections in the second half of the shot. Use `--spp 8` for a faster pass.

The script saves twelve frames at a time in lossless FFV1 files. Repeating the same command resumes at the first missing section. Reserve several gigabytes for the cache. Add `--compact` to remove temporary FFV1 files after each section passes a full decode check.

The encoder joins three sections without recompressing the video. It adds one continuous stereo track, checks frame count, duration and color tags, then decodes the finished file before replacing the output.

To render a single frame, pipe the finished RGBA64LE pixels to FFmpeg.

```sh
make -j2
mkdir -p renders
build/midnight --width 1920 --time 1.05 --spp 16 |
  ffmpeg -y -v error -f rawvideo -pixel_format rgba64le -video_size 1920x1080 \
    -i pipe:0 -frames:v 1 -pix_fmt rgb48le renders/frame.png
```

## Inside the shot

<details>
<summary>How the camera, fireworks and water work (spoilers)</summary>

The opening view is already a reflection. The camera looks down at a sheltered patch of lake. The stone disturbs the same surface the viewer has been looking at since the first frame. A focus pull follows the stone and a continuous tilt finally brings the opposite bank into view.

* [Scene.hpp](src/Scene.hpp) holds the camera and shell cues. [Fireworks.hpp](src/Fireworks.hpp) integrates air resistance, falling stars, cooling fragments, and smaller charges that break in flight.
* [Vapor.hpp](src/Vapor.hpp) deposits the history of the shell trajectories in a world-space volume. [Smoke.h](shaders/Smoke.h) computes illumination and shadowing, then integrates the drifting smoke along each camera ray.
* [Waves.hpp](src/Waves.hpp) calculates the surface displacement and slope from a pressure pulse. Its gravity-capillary dispersion relation gives different wavelengths different speeds. [Spray.hpp](src/Spray.hpp) computes the ejected sheets and droplets and the points where they land.
* [Lake.h](shaders/Lake.h) reflects each view ray about the local surface normal. It traces both the direct and reflected views of the stone and spray. The forest and village come from [Shore.hpp](src/Shore.hpp).
* [Main.mm](src/Main.mm) drives Metal from Objective-C++. [Film.metal](shaders/Film.metal) resolves shutter and aperture samples in linear light before lens diffusion, highlight compression and film grain.
* The [sound edit](audio/README.md) delays the reports of the distant fireworks. The five impacts sound close and move with the stone. The lossless stereo master is included, so the film can be rendered without rebuilding the mix.

</details>
