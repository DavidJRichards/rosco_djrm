| ============================================================================
| Pure Position-Independent Resident Kemojo IKBD + RTC IRQ2 TSR (68000–68030)
| ============================================================================
    .section .text.ikbd_tsr, "ax", @progbits
    .align 2

    .global tsr_blob_start
    .global tsr_efp_checkinput
    .global tsr_efp_recvchar
    .global tsr_irq2_isr
    .global tsr_irq3_hook
    .global tsr_state_area
    .global tsr_blob_end

    .global tsr_efp_printchar
    .global tsr_efp_print
    .global tsr_efp_println
    .global tsr_trap15_hook

.equ DUART_TBA,     0x00F00007  | Channel A Transmit Holding Register

| DUART Hardware Register Addresses (XR68C681 on odd byte boundaries)
.equ DUART_SRA,     0x00F00003
.equ DUART_RHRA,    0x00F00007
.equ DUART_MRB,     0x00F00011
.equ DUART_SRB,     0x00F00013
.equ DUART_CSRB,    0x00F00013
.equ DUART_CRB,     0x00F00015
.equ DUART_RHRB,    0x00F00017
.equ DUART_OPCR,    0x00F0001B  | Output Port Configuration Register
.equ DUART_OPR_SET, 0x00F0001D  | Bit 3 (0x08) asserts OP3 low  (Red LED ON)
.equ DUART_OPR_CLR, 0x00F0001F  | Bit 3 (0x08) releases OP3 high (Red LED OFF)

| Shared Low-RAM Mirror for memmon / exptest / xtui
.equ RTC_CNT_RAM,   0x000003F4
.equ MOUSE_X_RAM,   0x000003F8  | 16-bit clamped X (0..639)
.equ MOUSE_Y_RAM,   0x000003FA  | 16-bit clamped Y (0..479)
.equ MOUSE_BTN_RAM, 0x000003FC  | 8-bit buttons (bit 1 = Left, bit 0 = Right)

| State Block Offsets (relative to tsr_state_area)
.equ ST_MAGIC,      0           | 4 bytes: 'IKBD' (0x494B4244)
.equ ST_MODS,       4           | 1 byte:  bit0=LShift, bit1=RShift, bit2=Ctrl, bit3=Alt, bit4=Caps
.equ ST_MSTATE,     5           | 1 byte:  0=idle, 1=dx, 2=dy, 3=kbd_scancode
.equ ST_MHDR,       6           | 1 byte:  mouse header byte
.equ ST_KHEAD,      7           | 1 byte:  ring buffer head (0..31)
.equ ST_KTAIL,      8           | 1 byte:  ring buffer tail (0..31)
.equ ST_LED_STATE,  9           | 1 byte:  0 = Red LED OFF, 1 = Red LED ON
.equ ST_REARM_CNT,  10          | 1 byte:  100Hz ticks remaining until IRQ2 re-arm
.equ ST_RTC_CNT,    12          | 4 bytes: 32-bit RTC IRQ2 hit counter
.equ ST_OLD_VEC27,  16          | 4 bytes: saved ROM Level 3 (100Hz) vector
.equ ST_MOUSE_X,    20          | 2 bytes: int16_t accumulated mouse X
.equ ST_MOUSE_Y,    22          | 2 bytes: int16_t accumulated mouse Y
.equ ST_MOUSE_BTN,  24          | 1 byte:  bit 1 = Left, bit 0 = Right
.equ ST_MOUSE_PAD,  25          | 1 byte:  reserved/padding
.equ ST_OLD_TRAP15, 28          | 4 bytes: saved ROM TRAP #15 vector
.equ ST_KBUF,       32          | 32 bytes: ASCII ring buffer
.equ ST_OLD_PRINT,     64       | 4 bytes: saved ROM _EFP_PRINT
.equ ST_OLD_PRINTLN,   68       | 4 bytes: saved ROM _EFP_PRINTLN
.equ ST_OLD_PRINTCHAR, 72       | 4 bytes: saved ROM _EFP_PRINTCHAR

tsr_blob_start:
| ----------------------------------------------------------------------------
| Entry 0 (+0x00): One-time initialization routine called by installer
| ----------------------------------------------------------------------------
    movem.l %d0-%d2/%a0-%a1, -(%sp)

    lea     tsr_state_area(%pc), %a0
    move.l  #0x494B4244, ST_MAGIC(%a0)  | Store 'IKBD' signature
    clr.b   ST_MODS(%a0)
    clr.b   ST_MSTATE(%a0)
    clr.b   ST_MHDR(%a0)
    clr.b   ST_KHEAD(%a0)
    clr.b   ST_KTAIL(%a0)
    clr.b   ST_LED_STATE(%a0)
    move.b  #120, ST_REARM_CNT(%a0)
    clr.l   ST_RTC_CNT(%a0)
    clr.l   RTC_CNT_RAM
    move.w  #320, ST_MOUSE_X(%a0)       | Center X (640/2)
    move.w  #240, ST_MOUSE_Y(%a0)       | Center Y (480/2)
    clr.b   ST_MOUSE_BTN(%a0)
    clr.b   ST_MOUSE_PAD(%a0)
    move.w  #320, MOUSE_X_RAM           | Mirror centered X (0x000003F8)
    move.w  #240, MOUSE_Y_RAM           | Mirror centered Y (0x000003FA)
    clr.b   MOUSE_BTN_RAM               | Mirror buttons    (0x000003FC)

    move.b  #0x00, DUART_OPCR           | Set OP0..OP7 as general-purpose outputs
    move.b  #0x08, DUART_OPR_CLR        | Ensure Red DUART LED starts OFF

    | Configure XR68C681 DUART Channel B for 115200 8N1
    move.b  #0x20, DUART_CRB            | Reset Receiver B
    move.b  #0x30, DUART_CRB            | Reset Transmitter B
    move.b  #0x10, DUART_CRB            | Reset MRB pointer to MR1B
    move.b  #0x80, DUART_CRB            | Set Rx BRG Extend Bit (X=1)
    move.b  #0xA0, DUART_CRB            | Set Tx BRG Extend Bit (X=1)
    move.b  #0x13, DUART_MRB            | MR1B: 8N1, No RTS
    move.b  #0x07, DUART_MRB            | MR2B: Normal mode, 1 stop bit
    move.b  #0x88, DUART_CSRB           | 115200 bps
    move.b  #0x05, DUART_CRB            | Enable Tx and Rx B

    movem.l (%sp)+, %d0-%d2/%a0-%a1
    rts

| ----------------------------------------------------------------------------
| Entry 1: EFP_CHECKINPUT (returns D0.L = 1 if input ready, 0 if empty)
| ----------------------------------------------------------------------------
tsr_efp_checkinput:
    movem.l %d1-%d3/%a0-%a1, -(%sp)
    bsr.w   pump_ikbd

    lea     tsr_state_area(%pc), %a0
    move.b  ST_KHEAD(%a0), %d0
    cmp.b   ST_KTAIL(%a0), %d0
    bne.s   .chk_ready                  | Kemojo ring buffer non-empty

    btst    #0, DUART_SRA               | Check Channel A RxRDY
    bne.s   .chk_ready

    moveq   #0, %d0
    movem.l (%sp)+, %d1-%d3/%a0-%a1
    rts

.chk_ready:
    moveq   #1, %d0
    movem.l (%sp)+, %d1-%d3/%a0-%a1
    rts

| ----------------------------------------------------------------------------
| Entry 2: EFP_RECVCHAR (blocks until char ready on A or B, returns in D0.L)
| ----------------------------------------------------------------------------
tsr_efp_recvchar:
    movem.l %d1-%d3/%a0-%a1, -(%sp)
    lea     tsr_state_area(%pc), %a0

.recv_loop:
    bsr.w   pump_ikbd

    moveq   #0, %d1
    move.b  ST_KTAIL(%a0), %d1
    cmp.b   ST_KHEAD(%a0), %d1
    beq.s   .check_serial_a             | Kemojo buffer empty, check Channel A

    | Pop character from Kemojo ring buffer
    moveq   #0, %d0
    move.b  ST_KBUF(%a0, %d1.w), %d0
    addq.b  #1, %d1
    and.b   #0x1F, %d1
    move.b  %d1, ST_KTAIL(%a0)
    movem.l (%sp)+, %d1-%d3/%a0-%a1
    rts

.check_serial_a:
    btst    #0, DUART_SRA               | Check Channel A RxRDY
    beq.s   .recv_loop

    moveq   #0, %d0
    move.b  DUART_RHRA, %d0
    movem.l (%sp)+, %d1-%d3/%a0-%a1
    rts

| ----------------------------------------------------------------------------
| Entry 3: Level 2 (IRQ2) RTC 1Hz Red DUART LED Toggle & Single-Shot Masker
| ----------------------------------------------------------------------------
tsr_irq2_isr:
    move.l  %a0, -(%sp)
    lea     tsr_state_area(%pc), %a0

    addq.l  #1, ST_RTC_CNT(%a0)
    move.l  ST_RTC_CNT(%a0), RTC_CNT_RAM
    move.b  #120, ST_REARM_CNT(%a0)      | Cooldown 600 ms @ 200Hz (past 500 ms low phase)

    move.b  #0x00, DUART_OPCR           | Keep OP0..OP7 in GPIO mode after chain-load
    eor.b   #1, ST_LED_STATE(%a0)
    beq.s   .led_off
    move.b  #0x08, DUART_OPR_SET        | Red DUART LED ON  (OP3 low)
    bra.s   .irq2_done
.led_off:
    move.b  #0x08, DUART_OPR_CLR        | Red DUART LED OFF (OP3 high)

.irq2_done:
    movea.l (%sp)+, %a0
    ori.w   #0x0200, (%sp)              | Mask IRQ2 until 600 ms cooldown expires
    rte

| ----------------------------------------------------------------------------
| Entry 4: Level 3 (IRQ3 100Hz) Chained Hook to Re-Arm IRQ2 After Cooldown
| ----------------------------------------------------------------------------
tsr_irq3_hook:
    move.l  %a0, -(%sp)
    lea     tsr_state_area(%pc), %a0

    tst.b   ST_REARM_CNT(%a0)
    beq.s   .irq3_ensure_unmasked
    subq.b  #1, ST_REARM_CNT(%a0)
    bne.s   .irq3_chain

.irq3_ensure_unmasked:
    cmpi.w  #0x2700, 4(%sp)             | Respect critical sections (IPL == 7)
    beq.s   .irq3_chain
    andi.w  #0xF8FF, 4(%sp)
    ori.w   #0x0100, 4(%sp)             | Ensure IRQ2 (Level 2) stays enabled

.irq3_chain:
    move.l  ST_OLD_VEC27(%a0), -(%sp)
    movea.l 4(%sp), %a0
    move.l  (%sp)+, (%sp)
    rts

| ----------------------------------------------------------------------------
| Resident Serial Output Vectors (DUART Channel A) for Boot Serial Console Mode
| ----------------------------------------------------------------------------
ser_tx_d0:
.stx_wait:
    btst    #2, DUART_SRA               | Wait for Channel A TxRDY
    beq.s   .stx_wait
    move.b  %d0, DUART_TBA
    rts

tsr_efp_printchar:
    bra.s   ser_tx_d0

tsr_efp_print:
    movem.l %d0/%a0, -(%sp)
.sp_loop:
    move.b  (%a0)+, %d0
    beq.s   .sp_done
    bsr.s   ser_tx_d0
    bra.s   .sp_loop
.sp_done:
    movem.l (%sp)+, %d0/%a0
    rts

tsr_efp_println:
    bsr.s   tsr_efp_print
    move.l  %d0, -(%sp)
    moveq   #13, %d0
    bsr.s   ser_tx_d0
    moveq   #10, %d0
    bsr.s   ser_tx_d0
    move.l  (%sp)+, %d0
    rts

tsr_trap15_hook:
    cmp.b   #14, %d0                    | Task 14: Print null-terminated string at (A1)
    beq.s   .t15_pz
    cmp.b   #13, %d0                    | Task 13: Print null-terminated string at (A1) + CRLF
    beq.s   .t15_plnz
    cmp.b   #6, %d0                     | Task 6:  Print single char in D1.B
    beq.s   .t15_pc
    cmp.b   #1, %d0                     | Task 1:  Print D1.W chars at (A1)
    beq.s   .t15_plen
    cmp.b   #0, %d0                     | Task 0:  Print D1.W chars at (A1) + CRLF
    beq.s   .t15_plnlen
    move.l  %a0, -(%sp)
    lea     tsr_state_area(%pc), %a0
    move.l  ST_OLD_TRAP15(%a0), -(%sp)
    movea.l 4(%sp), %a0
    move.l  (%sp)+, (%sp)
    rts

.t15_pc:
    move.l  %d0, -(%sp)
    move.b  %d1, %d0
    bsr.s   ser_tx_d0
    move.l  (%sp)+, %d0
    rte

.t15_pz:
    movem.l %d0/%a0, -(%sp)
    movea.l %a1, %a0
    bsr.s   tsr_efp_print
    movem.l (%sp)+, %d0/%a0
    rte

.t15_plnz:
    movem.l %d0/%a0, -(%sp)
    movea.l %a1, %a0
    bsr.s   tsr_efp_println
    movem.l (%sp)+, %d0/%a0
    rte

.t15_plen:
    movem.l %d0-%d1/%a1, -(%sp)
    and.w   #0xFFFF, %d1
    beq.s   .t15_plen_done
    subq.w  #1, %d1
.t15_plen_lp:
    move.b  (%a1)+, %d0
    bsr.w   ser_tx_d0
    dbf     %d1, .t15_plen_lp
.t15_plen_done:
    movem.l (%sp)+, %d0-%d1/%a1
    rte

.t15_plnlen:
    movem.l %d0-%d1/%a1, -(%sp)
    and.w   #0xFFFF, %d1
    beq.s   .t15_plnlen_cr
    subq.w  #1, %d1
.t15_plnlen_lp:
    move.b  (%a1)+, %d0
    bsr.w   ser_tx_d0
    dbf     %d1, .t15_plnlen_lp
.t15_plnlen_cr:
    moveq   #13, %d0
    bsr.w   ser_tx_d0
    moveq   #10, %d0
    bsr.w   ser_tx_d0
    movem.l (%sp)+, %d0-%d1/%a1
    rte

| ----------------------------------------------------------------------------
| Helper: Drain DUART Channel B, decode framed IKBD packets, queue ASCII keys
| ----------------------------------------------------------------------------
push_byte:
    moveq   #0, %d2
    move.b  ST_KHEAD(%a0), %d2
    move.b  %d2, %d3
    addq.b  #1, %d3
    and.b   #0x1F, %d3
    cmp.b   ST_KTAIL(%a0), %d3
    beq.s   .push_full
    move.b  %d1, ST_KBUF(%a0, %d2.w)
    move.b  %d3, ST_KHEAD(%a0)
.push_full:
    rts

pump_ikbd:
    lea     tsr_state_area(%pc), %a0

.pump_loop:
    move.b  DUART_SRB, %d0
    andi.b  #0x70, %d0                  | Check OE (bit 4), PE (bit 5), or FE (bit 6)
    beq.s   .chk_rxrdy
.flush_oe:
    move.b  DUART_RHRB, %d0             | Discard stale byte from 3-byte FIFO
    btst    #0, DUART_SRB               | Any more stale bytes in FIFO?
    bne.s   .flush_oe
    move.b  #0x40, DUART_CRB            | Clear Channel B error status
    clr.b   ST_MSTATE(%a0)              | Re-sync packet state machine
    bra.s   .pump_loop

.chk_rxrdy:
    btst    #0, DUART_SRB               | Check Channel B RxRDY
    beq.w   .pump_done

    moveq   #0, %d0
    move.b  DUART_RHRB, %d0             | Read incoming IKBD byte

    | Check packet state machine (0=idle, 1=mouse_dx, 2=mouse_dy, 3=kbd_scancode)
    move.b  ST_MSTATE(%a0), %d1
    cmp.b   #1, %d1
    beq.s   .mouse_dx
    cmp.b   #2, %d1
    beq.s   .mouse_dy
    cmp.b   #3, %d1
    beq.w   .kbd_byte

    | State 0: Check for keyboard header (0xF6)
    cmp.b   #0xF6, %d0
    bne.s   .chk_mouse_hdr
    move.b  #3, ST_MSTATE(%a0)
    bra.w   .pump_loop

.chk_mouse_hdr:
    | State 0: Check for mouse header (0xF8..0xFB)
    cmp.b   #0xF8, %d0
    blo.w   .pump_loop                  | Ignore any unframed/stray byte
    cmp.b   #0xFB, %d0
    bhi.w   .pump_loop
    move.b  %d0, ST_MHDR(%a0)
    and.b   #0x03, %d0                  | Extract button bits (bit 1=Left, bit 0=Right)
    move.b  %d0, ST_MOUSE_BTN(%a0)
    move.b  #1, ST_MSTATE(%a0)
    bra.w   .pump_loop

.mouse_dx:
    ext.w   %d0
    add.w   ST_MOUSE_X(%a0), %d0
    bge.s   .mx_hi
    clr.w   %d0
.mx_hi:
    cmp.w   #639, %d0
    ble.s   .mx_ok
    move.w  #639, %d0
.mx_ok:
    move.w  %d0, ST_MOUSE_X(%a0)
    move.w  %d0, MOUSE_X_RAM
    move.b  #2, ST_MSTATE(%a0)
    bra.w   .pump_loop

.mouse_dy:
    ext.w   %d0
    neg.w   %d0                         | Atari ST IKBD +Y is up; invert for screen Y (0=top)
    add.w   ST_MOUSE_Y(%a0), %d0
    bge.s   .my_hi
    clr.w   %d0
.my_hi:
    cmp.w   #479, %d0
    ble.s   .my_ok
    move.w  #479, %d0
.my_ok:
    move.w  %d0, ST_MOUSE_Y(%a0)
    move.w  %d0, MOUSE_Y_RAM

    | Merge live button bits (1=L, 0=R) with latched click bits (7=L, 6=R) in MOUSE_BTN_RAM
    move.b  MOUSE_BTN_RAM, %d1
    and.b   #0xC0, %d1                  | Preserve existing unconsumed click latches (bits 7 & 6)
    move.b  ST_MOUSE_BTN(%a0), %d0
    btst    #1, %d0                     | Left button down?
    beq.s   .no_l_latch
    bset    #7, %d1                     | Latch Left-click edge
.no_l_latch:
    btst    #0, %d0                     | Right button down?
    beq.s   .no_r_latch
    bset    #6, %d1                     | Latch Right-click edge
.no_r_latch:
    or.b    %d0, %d1
    move.b  %d1, MOUSE_BTN_RAM

    clr.b   ST_MSTATE(%a0)
    bra.w   .pump_loop

.kbd_byte:
    clr.b   ST_MSTATE(%a0)

    | Separate release bit (bit 7) and scancode (bits 0..6)
    move.b  %d0, %d2                    | D2 = raw byte (bit 7 = released)
    and.w   #0x7F, %d0                  | D0 = scancode (0..127)

    | Check Modifier Scancodes
    cmp.b   #0x2A, %d0                  | Left Shift
    bne.s   .chk_rshift
    moveq   #0, %d1
    bra.s   .update_mod
.chk_rshift:
    cmp.b   #0x36, %d0                  | Right Shift
    bne.s   .chk_ctrl
    moveq   #1, %d1
    bra.s   .update_mod
.chk_ctrl:
    cmp.b   #0x1D, %d0                  | Control
    bne.s   .chk_alt
    moveq   #2, %d1
    bra.s   .update_mod
.chk_alt:
    cmp.b   #0x38, %d0                  | Alternate
    bne.s   .chk_caps
    moveq   #3, %d1

.update_mod:
    move.b  ST_MODS(%a0), %d3
    btst    #7, %d2
    bne.s   .clear_mod
    bset    %d1, %d3
    move.b  %d3, ST_MODS(%a0)
    bra.w   .pump_loop
.clear_mod:
    bclr    %d1, %d3
    move.b  %d3, ST_MODS(%a0)
    bra.w   .pump_loop

.chk_caps:
    cmp.b   #0x3A, %d0                  | Caps Lock (toggle on key down only)
    bne.s   .chk_arrows
    btst    #7, %d2
    bne.w   .pump_loop
    bchg    #4, ST_MODS(%a0)
    bra.w   .pump_loop

.chk_arrows:
    cmp.b   #0x48, %d0                  | Up -> ESC [ A
    bne.s   .chk_down
    moveq   #'A', %d1
    bra.s   .send_arrow
.chk_down:
    cmp.b   #0x50, %d0                  | Down -> ESC [ B
    bne.s   .chk_right
    moveq   #'B', %d1
    bra.s   .send_arrow
.chk_right:
    cmp.b   #0x4D, %d0                  | Right -> ESC [ C
    bne.s   .chk_left
    moveq   #'C', %d1
    bra.s   .send_arrow
.chk_left:
    cmp.b   #0x4B, %d0                  | Left -> ESC [ D
    bne.s   .chk_home
    moveq   #'D', %d1
    bra.s   .send_arrow

.chk_home:
    cmp.b   #0x47, %d0                  | Home -> ESC [ H
    bne.s   .chk_end
    moveq   #'H', %d1
    bra.s   .send_arrow

.chk_end:
    cmp.b   #0x4F, %d0                  | End -> ESC [ F
    bne.s   .chk_pgup
    moveq   #'F', %d1

.send_arrow:
    btst    #7, %d2
    bne.w   .pump_loop
    move.b  %d1, -(%sp)
    moveq   #27, %d1
    bsr.w   push_byte
    moveq   #'[', %d1
    bsr.w   push_byte
    move.b  (%sp)+, %d1
    bsr.w   push_byte
    bra.w   .pump_loop

.chk_pgup:
    cmp.b   #0x49, %d0                  | PageUp -> ESC [ 5 ~
    bne.s   .chk_pgdn
    moveq   #'5', %d1
    bra.s   .send_tilde_nav

.chk_pgdn:
    cmp.b   #0x51, %d0                  | PageDown -> ESC [ 6 ~
    bne.s   .chk_del
    moveq   #'6', %d1

.send_tilde_nav:
    btst    #7, %d2
    bne.w   .pump_loop
    move.b  %d1, -(%sp)
    moveq   #27, %d1
    bsr.w   push_byte
    moveq   #'[', %d1
    bsr.w   push_byte
    move.b  (%sp)+, %d1
    bsr.w   push_byte
    moveq   #'~', %d1
    bsr.w   push_byte
    bra.w   .pump_loop

.chk_del:
    cmp.b   #0x53, %d0                  | Delete -> 0x7F (DEL)
    bne.s   .regular_key
    btst    #7, %d2
    bne.w   .pump_loop
    moveq   #0x7F, %d1
    bsr.w   push_byte
    bra.w   .pump_loop

.regular_key:
    btst    #7, %d2                     | Ignore key release for regular keys
    bne.w   .pump_loop

    cmp.b   #0x60, %d0                  | UK Non-US \ / | key (next to Left Shift)
    bne.s   .chk_table_bounds
    moveq   #92, %d1                    | '\'
    move.b  ST_MODS(%a0), %d2
    and.b   #0x03, %d2
    beq.w   .push_char
    moveq   #'|', %d1
    bra.w   .push_char

.chk_table_bounds:
    cmp.w   #0x3C, %d0                  | Bounds check scancode table
    bhs.w   .pump_loop

    | Look up unshifted ASCII character
    lea     keymap_normal(%pc), %a1
    move.b  (%a1, %d0.w), %d1
    beq.w   .pump_loop                  | Ignore unmapped keys

    | Check Shift (bit 0 or bit 1)
    move.b  ST_MODS(%a0), %d3
    move.b  %d3, %d2
    and.b   #0x03, %d2                  | D2 != 0 if LShift or RShift held
    beq.s   .no_shift
    lea     keymap_shift(%pc), %a1
    move.b  (%a1, %d0.w), %d1
.no_shift:

    | Check Caps Lock (bit 4) for alphabetic keys ('a'..'z')
    btst    #4, %d3
    beq.s   .no_caps
    lea     keymap_normal(%pc), %a1
    move.b  (%a1, %d0.w), %d0           | Base unshifted char
    cmp.b   #'a', %d0
    blo.s   .no_caps
    cmp.b   #'z', %d0
    bhi.s   .no_caps
    eor.b   #0x20, %d1                  | Toggle case
.no_caps:

    | Check Ctrl (bit 2) for letters ('a'..'z' -> 0x01..0x1A)
    btst    #2, %d3
    beq.s   .push_char
    or.b    #0x20, %d1                  | Force lowercase
    cmp.b   #'a', %d1
    blo.s   .push_char
    cmp.b   #'z', %d1
    bhi.s   .push_char
    sub.b   #('a' - 1), %d1

.push_char:
    bsr.w   push_byte
    bra.w   .pump_loop

.pump_done:
    rts


| ----------------------------------------------------------------------------
| PC-Relative Keymap Tables (kept inside .text.ikbd_tsr)
| ----------------------------------------------------------------------------
keymap_normal:
    .byte 0,   27,  '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', 8,   9
    .byte 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', 13,  0,   'a', 's'
    .byte 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', 39,  '`', 0,   '#', 'z', 'x', 'c', 'v'
    .byte 'b', 'n', 'm', ',', '.', '/', 0,   '*', 0,   ' ', 0,   0

keymap_shift:
    .byte 0,   27,  '!', '"', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', 8,   9
    .byte 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', 13,  0,   'A', 'S'
    .byte 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '@', '~', 0,   '~', 'Z', 'X', 'C', 'V'
    .byte 'B', 'N', 'M', '<', '>', '?', 0,   '*', 0,   ' ', 0,   0

    .align 4
tsr_state_area:
    .space 80
tsr_blob_end:
