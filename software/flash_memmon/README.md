## 2a. Flash ROM Slot Map (`$00E00000 – $00EFFFFF`)

The `rosco_m68k` Classic v2 (`hugerom`) Flash ROM is partitioned into dedicated, non-overlapping slots programmed via **`flash_memmon`** (`FLASHMEM.BIN`) and selected at cold boot via **`kemojo_ikbd`** (`ROSCODE1.BIN`) or `bootcfg`:

| Address Range | Size | SST Sectors | Image / Slot | Signature |
| :--- | :--- | :--- | :--- | :--- |
| **`$00E00000 – $00E0FFFF`** | `64 KB` | `0..7` | `rosco_m68k` Boot Firmware (`hugerom`) | Vector table |
| **`$00E10000 – $00E4FFFF`** | `256 KB` | `8..39` | `EmuTOS` ROM (`[E]`) | ROM header |
| **`$00E50000 – $00E6FFFF`** | `128 KB` | `40..55` | `MEMMON_R.BIN` (`[R]` Memmon ROM) | `"MEM0"` (`$4D454D30`) |
| **`$00E70000 – $00EAFFFF`** | `256 KB` | `56..87` | `XTUI_R.BIN` (`[X]` XTUI ROM) | `"XTUI"` (`$58545549`) |
---

## Features & Safety Guards

* **Hardware JEDEC Detection:** Reads Manufacturer and Device IDs from both Even (`0x00E00000`) and Odd (`0x00E00001`) SST39SF040 chips before touching Flash.
* **Strict Sector Range Protection:** Only erases and programs SST sectors `40..55` (`0x00E50000`–`0x00E6FFFF`). Lower boot firmware (`0x00E00000`) and EmuTOS (`0x00E10000`) sectors are never addressed.
* **Interrupt-Safe Programming:** Disables CPU interrupts during Flash sector erase and byte programming, then re-enables them before verifying the full image byte-for-byte against the SD staging buffer.
* **ROM Presence Header (`"MEM0"`):** `memmon_rom.bin` embeds `0x4D454D30` (`"MEM0"`) at `0x00E50004` so `kemojo_ikbd`'s `[R]` boot menu option verifies Flash integrity before jumping to `0x00E50000`.

---

## Building & Flashing Workflow

### 1. Build & Stage `MEMMON_R.BIN`
From `software/memmon/`:

    make rom        # Produces memmon_rom.bin linked at 0x00E50000 (ROM) + 0x00028000 (RAM)
    make romsd      # Copies to MEMMON_R.BIN and uploads to SD card via Kermit

### 2. Build & Run `flash_memmon`
Ensure the Flash write-enable jumper (**JP3**) is installed on your `rosco_m68k` board. From `software/flash_memmon/`:

    make            # Produces flash_memmon.bin
    make rxg        # Uploads to SD card and launches via memmon

Confirm with `Y` at the prompt to erase sectors `40..55`, write `/MEMMON_R.BIN`, and verify the programmed Flash region.

### 3. Booting `memmon` from Flash
* **From `kemojo_ikbd` Boot Menu:** Press **`R`** (`Memmon ROM 0x00E50000`) to jump directly into Flash `memmon` in milliseconds and save `[R]` as your DS1307 NVRAM default.
* **From `memmon` (`030>`):** Run `bootcfg boot r` to persist ROM boot in DS1307 NVRAM, or test immediately with `go e50000`.

---

## License

MIT License — compatible with `rosco_m68k` software examples.
