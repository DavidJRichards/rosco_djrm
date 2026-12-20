# Flash ROM `memmon` Updater (`rosco_m68k` + 2× SST39SF040)

A standalone Flash EEPROM programmer for the **rosco_m68k** (1 MB logical ROM via `2 × SST39SF040` in even/odd 16-bit configuration) that writes the Execute-In-Place (`XIP`) build of `memmon` (`/MEMMON_R.BIN`) to upper Flash at **`0x00E50000`** and verifies every programmed byte.

---

## 1 MB Flash Memory Map (`0x00E00000`–`0x00EFFFFF`)

Each SST39SF040 chip provides 512 KB (`128 × 4 KB` erase sectors), giving `128 × 8 KB` logical sector pairs on the 68030 data bus:

| Logical Address | SST Sector Pair | Size | Contents |
| :--- | :--- | :--- | :--- |
| `0x00E00000`–`0x00E0FFFF` | `0..7` | 64 KB | `rosco_m68k` Boot Firmware (`hugerom` v2.42) — **untouched** |
| `0x00E10000`–`0x00E4FFFF` | `8..39` | 256 KB | WIP EmuTOS ROM image (`[E]` boot menu option) — **untouched** |
| `0x00E50000`–`0x00E6FFFF` | `40..55` | 128 KB | **`memmon` ROM XIP (`[R]` boot menu option)** |
| `0x00E70000`–`0x00EFFFFF` | `56..127` | 576 KB | Available for future ROM payloads (e.g., `kemojo_ikbd` TSR) |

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
