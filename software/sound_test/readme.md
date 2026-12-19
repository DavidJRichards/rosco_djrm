# Xosera Stereo Audio Verification (`sound_test`)

A lightweight interactive test utility for verifying **Xosera** 4-channel stereo 8-bit PCM audio playback (`AUD0`–`AUD3`) on the **rosco_m68k** before integrating audio engines into larger games.

---

## Features

* **Zero VRAM Footprint:** Stores 32-byte (16-word) square and triangle waveforms in upper Tile RAM (`XR_TILE_ADDR + 0x0F00`) using `MAKE_AUD_LENGTH(1, 15)` so main video RAM remains completely untouched.
* **Non-Blocking VBlank Sequencer:** Steps frequency (`AUD0_PERIOD`) and stereo left/right volume envelopes (`AUD0_VOL`) at 60 Hz without busy-wait delays.

---

## Controls

| Key | Sound Effect |
| :--- | :--- |
| `1` | Move blip (short square tick) |
| `2` | Rotate chirp (2-step upward pitch sweep) |
| `3` | Hard-drop thud (low triangle punch with decay) |
| `4` | Line clear (4-note ascending stereo arpeggio) |
| `5` | Tetris 4-line fanfare |
| `6` | Game over descending cadence |
| `Q` | Silence audio channels (`AUD_CTRL = 0`) and exit |

---

## Building

From `software/sound_test/`, run:

    make clean && make

This produces `sound_test.bin`.

---

## License

MIT License — compatible with `rosco_m68k` software examples.
