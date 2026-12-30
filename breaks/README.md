# Your own breaks

Put WAVs here and build (`./web.sh` for the browser, `./build.sh` for the FM-1). Each one replaces the synthesised break
of that name: `AMEN`, `FUNKY`, `THINK`, `APACHE`, `IMPEACH`, `HOTPANTS`.

- **A loop:** `breaks/AMEN.wav`, trimmed to exactly 1, 2 or 4 bars. It is cut into 16 eighth notes over two bars. One bar is
  played twice; of four bars the first two are used. The tempo comes from the length.
- **Slices:** `breaks/AMEN/01.wav` to `16.wav`, one hit each, up to 0.36 seconds. Missing numbers are silent. White key 1
  plays `01.wav`, and so on. Turn SYNC down on the break's sound page to hear them at their own pitch.

16, 24 or 32-bit, any sample rate, mono or stereo. They become 22 kHz mono. All six together may take about 400,000
bytes, which is about 36 seconds.

If you ship recordings, change the `sounds` line in `fmhub.json`: it says that none are used.
