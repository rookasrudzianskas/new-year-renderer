# Midnight sound edit

`midnight.flac` is the ready-to-mux stereo master. Start it at picture time zero. It contains exactly 960,000 sample frames at 48 kHz, 24-bit. The mix measures −17.3 LUFS integrated and −1.6 dBTP. Use 320 kb/s AAC for the MP4.

The main shell breaks lead their reports by 280–490 ms. Three smaller bursts beyond the forest have softer reports after 840–870 ms. Near 11 seconds, the distant crowd and the rolling echoes fall away. Five short impacts cross the stereo field and the lake stays audible under the last shells.

## Rebuild or retime

Run `python3 audio/mix.py` from the repository root with NumPy, SciPy and FFmpeg installed. This replaces `audio/midnight.flac`. The offline edit reads the 20 trimmed, level-matched sound effects in `effects.flac`. Its sample ranges are indexed in `BANK`.

Change the visual time in seconds and the horizontal position from −1 to +1 in `SHELLS` or `SKIPS`. The mixer applies the propagation delay separately. For larger timing changes, adjust the background swells and the volume curves in `fireworks()` and `lake()`.
