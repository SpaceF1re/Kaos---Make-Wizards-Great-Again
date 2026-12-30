# The breaks

Eight are built into the firmware: `AMEN`, `FUNKY`, `THINK`, `APACHE`, `IMPEACH`, `HOTPANTS`, `SYNTHSUB`, `HIHACHE`.
Each is a WAV here and a `.cut` file: the tempo, then where the sixteen slices start, in seconds.

| | Record, as the files were labelled | Bars | BPM |
|---|---|---|---|
| AMEN | The Winstons, Amen Brother | 4 | 142.7 |
| FUNKY | James Brown, Funky Drummer | 2 | 97.6 |
| THINK | Lyn Collins, Think (About It) | 1 | 111.4 |
| APACHE | Incredible Bongo Band, Apache | 2 | 116.1 |
| IMPEACH | The Honey Drippers, Impeach the President | 1 | 96.9 |
| HOTPANTS | 20th Century Steel Band, Hot Pants | 1 | 121.2 |
| SYNTHSUB | Melvin Bliss, Synthetic Substitution | 2 | 93.8 |
| HIHACHE | Lafayette Afro Rock Band, Hihache | 2 | 104.9 |

The slices are eighth notes: 16 for two bars, 8 for one. AMEN has four bars: its slices are the first two, and the whole loop plays
all four. FIND and GRID in the sample editor cut them other ways, up to 16 slices.

`tools/cutbreaks.py FOLDER` cut them from longer recordings: its table says which file, where the loop starts and how many
bars, and it fits the tempo and the first beat to the hits.

## Changing one

Put your own here and build (`./web.sh` for the browser, `./build.sh` for the FM-1).

- **A loop:** `breaks/AMEN.wav`, trimmed to 1, 2 or 4 bars. Without a `.cut` file the tempo comes from the length and the slices are even.
- **Slices:** a folder `breaks/AMEN/` with `01.wav` to `16.wav`, one hit each, up to a second.
- **Neither:** a synthesised stand-in from `tools/mkbreaks.c`.

16, 24 or 32-bit, any sample rate, mono or stereo. They become 22 kHz mono. All eight together may take 400,000 bytes, about
36 seconds; these take 362,013.

To load a sample without building, use the loader under the browser version (`docs/play/index.html`).

## Rights

These are cuts from commercial records and are not cleared; the rights are with their owners. The MPL-2.0 licence of the code does not cover them. Whoever publishes a build answers for their use.
