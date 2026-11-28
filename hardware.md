# Hardware Schematic & Wiring Reference

Complete schematic and pin-level interconnection reference for the **rosco_m68k Classic v2 (68030)** dual-PLD I/O and parallel expansion board.

---

## 1. System Architecture Block Diagram

```mermaid
flowchart LR
    subgraph CPU["rosco_m68k Classic v2 (JP3)"]
        BUS["A1..A6, /IOSEL, /AS, /LDS, R/W"]
        DATA["D0..D7"]
        IRQ2["JP3 Pin 28 (/IRQ2)"]
        DSACK["JP3 Pin 57 (/DSACK0)"]
    end

    subgraph PLD1["U1: ATF22V10C (rosco_22v10_io Rev 27)"]
        P1_DEC["Address Decode ($F00043..$F00057)"]
        P1_I2C["Open-Drain I2C + 1-Wire"]
    end

    subgraph PLD2["U2: ATF22V10C (rosco_22v10_par Rev 01)"]
        P2_DEC["Parallel Decode ($F00051..$F00057)"]
    end

    subgraph SENSORS["Serial Buses & Interrupts"]
        RTC["Tiny RTC: DS1307 (0x68) + 24C32 (0x50)"]
        TEMP["DS18B20 1-Wire Temp Sensor"]
        BTN["Push-Button + 4.7k Pull-Up"]
    end

    subgraph PARALLEL["8-Bit Parallel Ports"]
        IN1["U3: 74HCT541 #1 ($F00051 In)"]
        OUT1["U4: 74HCT574 #1 ($F00053 Out)"]
    end

    BUS --> PLD1
    DATA <--> PLD1
    DATA <--> IN1
    DATA --> OUT1

    PLD1 -- "Pin 19 (/DSACK0 via 1N4148)" --> DSACK
    PLD1 -- "Pin 20 (/CARD_CS)" --> PLD2
    BUS -- "A1..A4, R/W" --> PLD2

    PLD1 -- "Pin 21 SDA / Pin 22 SCL (+4.7k)" <--> RTC
    PLD1 -- "Pin 23 OW_DQ (+4.7k)" <--> TEMP
    BTN -- "PLD1 Pin 11" --> PLD1
    BTN -- "BAT85 Schottky" --> IRQ2
    RTC -- "SQW (1Hz + Jumper)" --> IRQ2

    PLD2 -- "Pin 14 (/IN_A_OE)" --> IN1
    PLD2 -- "Pin 15 (OUT_A_CP)" --> OUT1
```

---

## 2. ASCII Pin-to-Pin Schematic

```text
  rosco_m68k JP3                  U1: ATF22V10C (PLD #1 - Rev 27)
  --------------                  -------------------------------
  Pin 16 (/IOSEL) --------------> [ 1  IOSEL          VCC 24 ] <--- +5V (+100nF)
  Pin 11 (A5) ------------------> [ 2  A5             OW_DQ 23 ] <---+--[4.7k]--+5V
  Pin 10 (A4) ----------+-------> [ 3  A4             SCL   22 ] <---+--[4.7k]--+5V
  Pin 20 (/LDS) --------|-------> [ 4  /LDS           SDA   21 ] <---+--[4.7k]--+5V
  Pin 9  (A3) ----------|-------> [ 5  A3          /CARD_CS 20 ] --------+
  Pin 8  (A2) ----------|-------> [ 6  A2           /DSACK0 19 ] ---|>|--+---> JP3 Pin 57
  Pin 7  (A1) ----------|-------> [ 7  A1         SDA_LATCH 18 ]  1N4148
  Pin 18 (/AS) ---------|-------> [ 8  /AS        SCL_LATCH 17 ]
  Pin 21 (R/W) ---------|-------> [ 9  R/W         OW_LATCH 16 ]
  Pin 12 (A6) ----------|-------> [ 10 A6                D1 15 ] <----------> JP3 D1
  +5V --[4.7k]--+-------|-------> [ 11 SIGNAL_IN2        D0 14 ] <----------> JP3 D0
  GND ----------|---+---|-------> [ 12 GND            D2_IN 13 ] <----------- JP3 D2

                |   |   |
       [PushBtn]+   |   |         U2: ATF22V10C (PLD #2 - Rev 01)

                |   |   |         -------------------------------
                +---|<|-+-------- [ 1  /CARD_CS       VCC 24 ] <--- +5V (+100nF)
             BAT85  |   +-------> [ 2  A4              NC 23 ]
         (Cathode   |   +-------> [ 3  A3              NC 22 ]
          to Btn)   |   +-------> [ 4  A2              NC 21 ]

                |   |   +-------> [ 5  A1              NC 20 ]
                |   |   +-------> [ 6  R/W             NC 19 ]
                |   |   +-------> [ 7  GND             NC 18 ]
                |   |   +-------> [ 8  GND       OUT_B_CP 17 ] ---> 74HCT574 #2 Pin 11
                |   |   +-------> [ 9  GND       /IN_B_OE 16 ] ---> 74HCT541 #2 Pins 1,19
                |   |   +-------> [ 10 GND       OUT_A_CP 15 ] ---> 74HCT574 #1 Pin 11
                |   |   +-------> [ 11 GND       /IN_A_OE 14 ] ---> 74HCT541 #1 Pins 1,19
                +---+------------ [ 12 GND            GND 13 ] <--- GND

  JP3 Pin 28 (/IRQ2) <----+------ BAT85 Anode (Manual Button Interrupt)
                          +------ [2-Pin Jumper] <--- Tiny RTC SQW (1Hz)
```

---

## 3. Parallel Port IC Wiring (`$00F00051` & `$00F00053`)

### U3: 74HCT541 #1 — 8-Bit Digital Input Buffer (`$00F00051` Read)

| 74HCT541 Pin | Signal | Connection |
| :--- | :--- | :--- |
| **1, 19** | `/OE1`, `/OE2` | **U2 (PLD #2) Pin 14** (`/IN_A_OE`) |
| **2..9** | `A0..A7` | External Digital Inputs (`10 kΩ` pull-ups/pull-downs on unused pins) |
| **10** | `GND` | `GND` |
| **18..11** | `Y0..Y7` | **68030 Data Bus `D0..D7`** (`Y0 = D0`, `Y7 = D7`) |
| **20** | `VCC` | `+5V` (`100 nF` ceramic decoupling cap to Pin 10) |

### U4: 74HCT574 #1 — 8-Bit Digital Output Latch (`$00F00053` Write)

| 74HCT574 Pin | Signal | Connection |
| :--- | :--- | :--- |
| **1** | `/OE` | **`GND`** (outputs continuously enabled) |
| **2..9** | `D0..D7` | **68030 Data Bus `D0..D7`** (`D0 = Pin 2`, `D7 = Pin 9`) |
| **10** | `GND` | `GND` |
| **11** | `CP` | **U2 (PLD #2) Pin 15** (`OUT_A_CP`, latches on rising edge `0 -> 1`) |
| **19..12** | `Q0..Q7` | External Latched Outputs (`Q0 = Bit 0`, `Q7 = Bit 7`) |
| **20** | `VCC` | `+5V` (`100 nF` ceramic decoupling cap to Pin 10) |

---

## 4. Complete I/O Address Map

| Address | R/W | Device | Bit Assignments |
| :--- | :--- | :--- | :--- |
| `0x00F00043` | R/W | **U1 (PLD #1)** Serial Port | **Bit 0:** I2C `SDA` (Pin 21)<br>**Bit 1:** I2C `SCL` (Pin 22)<br>**Bit 2:** 1-Wire `OW_DQ` (Pin 23, write-only via `D2_IN`) |
| `0x00F0004D` | R | **U1 (PLD #1)** Button Port | **Bit 1:** Push-button input (Pin 11, active-low) |
| `0x00F0004F` | R | **U1 (PLD #1)** 1-Wire Read | **Bit 0:** `SDA_LATCH` loopback<br>**Bit 1:** Direct 1-Wire `OW_DQ` bus readback |
| `0x00F00051` | R | **U3 (74HCT541 #1)** | **Bits 7..0:** Parallel Input Port A (`IN_A[7:0]`) |
| `0x00F00053` | W | **U4 (74HCT574 #1)** | **Bits 7..0:** Parallel Output Latch A (`OUT_A[7:0]`) |
| `0x00F00055` | R | **U5 (74HCT541 #2)** | **Bits 7..0:** Parallel Input Port B (`IN_B[7:0]`, optional) |
| `0x00F00057` | W | **U6 (74HCT574 #2)** | **Bits 7..0:** Parallel Output Latch B (`OUT_B[7:0]`, optional) |
