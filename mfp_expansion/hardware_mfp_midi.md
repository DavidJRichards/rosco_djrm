# MC68901 MFP & MC6850 MIDI Expansion Board (v1)

Hardware specification, address map, and schematic for the **PLCC-52 MC68901 Multi-Function Peripheral** and **DIP-24 MC6850 Atari-compatible MIDI ACIA** expansion board for the **rosco_m68k Classic v2 (68030)**.

---

## 1. Block Schematic

![schematic](images/hardware_schematic_mfp_midi.svg)
	
---

## 2. Address Map & Clock Tree Summary

| Address Range | Device | Registers | Bus Handshake |
| :--- | :--- | :--- | :--- |
| **`$00F00061`–`$00F0008F`** | **MC68901 MFP** (`PLCC-52`) | 24 odd-byte registers (`RS1..RS5 = A1..A5`) | Native MC68901 open-drain `/DTACK` & `/IACK` (`IRQ5`) |
| **`$00F00091`–`$00F00093`** | **MC6850 ACIA** (`DIP-24`) | `$91` Control/Status (`RS=0`), `$93` Tx/Rx Data (`RS=1`) | `ATF22V10C` `ACIA_E` + open-drain `/DSACK0` (`1N4148`) |
| **`$00F00095`–`$00F0009F`** | **Spare Decode** (`Pin 22`) | Reserved future peripheral select (`/SPARE_CS`) | — |

### Derived Clocks (`4.000 MHz` Canned Oscillator → `ATF22V10C` Pin 1)
* **`Q0` (Pin 14) = `2.000 MHz` (`÷2`):** Feeds MC68901 `XTAL1` / timer prescalers.
* **`Q1` (Pin 15) = `1.000 MHz` (`÷4`):** Internal counter stage.
* **`Q2` (Pin 16) = `500.000 kHz` (`÷8`):** Feeds MC6850 `TxCLK` and `RxCLK`; in `÷16` mode (`CR1:CR0 = 01`), produces an exact **`31,250.00 Hz`** MIDI baud rate.