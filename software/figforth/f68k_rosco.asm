*  68000 FIG-FORTH 1.0 FOR rosco_m68k (Xosera XANSI + IKBD + FAT32 /FORTH.SCR)
*  Assembled at exact runtime address ORG $2100 (16-bit signed space $2100..$7FFE)
*
        ORG     $2100

* RELEASE & VERSION NUMBERS
FIGREL  EQU     1
FIGREV  EQU     0
USRVER  EQU     1

* ASCII CHARACTERS USED
ACR     EQU     $0D
BELL    EQU     $07
BSIN    EQU     $7F
BSOUT   EQU     $08
LF      EQU     $0A
FF      EQU     $0C

* MEMORY ALLOCATION (Inside 16-bit signed address window $2100..$7FFE)
BM      EQU     $2200           * START OF DISK BUFFERS ($2200)
EM      EQU     $7FFE           * TOP OF 16-BIT SIGNED FORTH SPACE (32KB)
NSCR    EQU     2               * 2 SCREEN BUFFERS IN RAM
KBBUF   EQU     1024            * 1024 DATA BYTES PER SCREEN BUFFER
BSCRN   EQU     $400/KBBUF      * 1 BUFFER/SCREEN
RTS     EQU     $200            * USER PAGE & RETURN STACK SPACE
USS     EQU     $200            * USER STACK SPACE & TIB

CO      EQU     KBBUF+4         * 1028 BYTES/BUFFER
NBUF    EQU     NSCR*BSCRN      * 2 BUFFERS (2056 BYTES)
BUF1    EQU     BM              * $2200
BUFE    EQU     BUF1+NBUF*CO    * $2A08
INITS0  EQU     BUFE+USS-2      * $2C06
USPAG   EQU     BUFE+USS        * $2C08
INITR0  EQU     USPAG+RTS-2     * $2E06

*-------------------------------------------------------------
* FIXED VECTOR TABLE AT $2100 (Filled in by C kmain() at startup)
*-------------------------------------------------------------
ENTRY_COLD:     BRA.W   COLD+2          * $2100: Entry from C kmain()
VEC_RW_BLOCK:   DC.L    0               * $2104: &forth_rw_block
VEC_SCR_EDIT:   DC.L    0               * $2108: &forth_screen_editor
VEC_INC_OPEN:   DC.L    0               * $210C: &forth_include_open
VEC_INC_GETC:   DC.L    0               * $2110: &forth_include_getchar
VEC_BYE:        DC.L    0               * $2114: &forth_bye
SAVED_A7:       DC.L    0               * $2118: Saved fig-FORTH A7 during C calls

*-------------------------------------------------------------
* rosco_m68k TRAP #14 & C-BRIDGE I/O SUBROUTINES ($2118..$21FF)
*-------------------------------------------------------------
XEMIT:  MOVEM.L D1/A0-A1,-(A7)
        AND.L   #$0000007F,D0   * Strip fig-FORTH bit-7 name delimiter for XANSI
        CMP.B   #BSOUT,D0       * Backspace ($08)? Visually erase with BS + Space + BS
        BNE.S   XEMIT_CH
        MOVEQ   #BSOUT,D0
        MOVEQ   #4,D1
        TRAP    #14
        MOVEQ   #' ',D0
        MOVEQ   #4,D1
        TRAP    #14
        MOVEQ   #BSOUT,D0
XEMIT_CH:
        MOVEQ   #4,D1           * _EFP_PRINTCHAR (D0=char, D1=4)
        TRAP    #14
        MOVEM.L (A7)+,D1/A0-A1
        RTS

* Draw or clear a visible green block cursor at the current XANSI position
XCUR_ON:
        LEA     CUR_ON_STR(PC),A0
        MOVEQ   #0,D1           * _EFP_PRINT (A0=str, D1=0)
        TRAP    #14
        RTS

XCUR_OFF:
        LEA     CUR_OFF_STR(PC),A0
        MOVEQ   #0,D1           * _EFP_PRINT (A0=str, D1=0)
        TRAP    #14
        RTS

CUR_ON_STR:  DC.B 27,'[0;30;42m ',27,'[0;37;40m',8,0
CUR_OFF_STR: DC.B ' ',8,0
        EVEN

XKEY:   MOVEM.L D1/A0-A1,-(A7)
        MOVE.L  A7,SAVED_A7
        MOVEA.L $00000414,A7
        SUBA.W  #$400,A7
        MOVE.L  VEC_INC_GETC,A0
        JSR     (A0)
        MOVEA.L SAVED_A7,A7
        TST.W   D0
        BPL.S   XKEY_OK         * Streaming from INCLUDE file; no cursor needed
        BSR.S   XCUR_ON
        MOVEQ   #17,D1          * _EFP_INPUTCHAR (IKBD + serial)
        TRAP    #14
        MOVE.L  D0,-(A7)
        BSR.S   XCUR_OFF
        MOVE.L  (A7)+,D0
        AND.W   #$007F,D0
        CMP.B   #$08,D0         * Normalize Ctrl-H / Backspace (0x08) to BSIN (0x7F)
        BNE.S   XKEY_OK
        MOVE.W  #BSIN,D0
XKEY_OK:
        MOVEM.L (A7)+,D1/A0-A1
        RTS

XCR:    MOVEQ   #ACR,D0
        JSR     XEMIT
        MOVEQ   #LF,D0
        JSR     XEMIT
        RTS

XQTERM: MOVEM.L D1/A0-A1,-(A7)
        MOVEQ   #18,D1          * _EFP_CHECKINPUT (D1=18 -> returns bool in D0)
        TRAP    #14
        AND.W   #1,D0
        MOVEM.L (A7)+,D1/A0-A1
        RTS

XRSLW:  MOVEM.L D0-D2/A0-A2,-(A7)
        MOVE.W  (A3)+,D0        * flag (1=read, 0=write)
        MOVE.W  (A3)+,D1        * blk#
        MOVEQ   #0,D2
        MOVE.W  (A3)+,D2        * 16-bit buffer addr
        MOVE.L  A7,SAVED_A7
        MOVEA.L $00000414,A7
        SUBA.W  #$400,A7
        MOVE.L  D0,-(A7)
        MOVE.L  D1,-(A7)
        MOVE.L  D2,-(A7)
        MOVE.L  VEC_RW_BLOCK,A0
        JSR     (A0)
        MOVEA.L SAVED_A7,A7
        MOVEM.L (A7)+,D0-D2/A0-A2
        RTS

*---------------------------------------------------
* START OF FORTH DICTIONARY (Aligned at $2F00)
*---------------------------------------------------
        DS.B    $2F00-*,0

DP0:                            * START OF FORTH DICTIONARY
        DC.B    $83             * LIT
        DC.B    'LI'
        DC.B    $80+'T'
        DC.W    0               * (LFA)=0 MARKS END OF DICTIONARY
LIT:    DC.W    2+*             * (S1) <- ((IP))
        MOVE.W  (A4)+,-(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $87             * EXECUTE
        DC.B    'EXECUT'
        DC.B    $80+'E'
        DC.W    LIT-6
EXEC:   DC.W    2+*
        MOVE.W  (A3)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$86           * BRANCH
        DC.B    'BRANC'
        DC.B    $80+'H'
        DC.W    EXEC-$0A
BRAN:   DC.W    2+*             * (IP) <- (IP) + ((IP))
        MOVE.W  (A4),D0
        ADD.W   D0,A4
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $87             * 0BRANCH
        DC.B    '0BRANC'
        DC.B    $80+'H'
        DC.W    BRAN-$09
ZBRAN:  DC.W    2+*
        TST.W   (A3)+
        BEQ.S   BRAN+2
        ADDQ.W  #2,A4
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$86           * (LOOP)
        DC.B    '(LOOP'
        DC.B    $80+')'
        DC.W    ZBRAN-$0A
XLOOP:  DC.W    2+*
        ADD.W   #1,(A7)         * Increment current count
XLOO2:  MOVE.W  2(A7),D0        * Limit = current?
        CMP.W   (A7),D0
        BHI.S   XLOO3           * Branch if limit>current
        ADD.W   #2,A4           * Clean up and leave
        ADD.W   #4,A7
        BRA.S   XLOO4
XLOO3:  MOVE.W  (A4),D0
        ADD.W   D0,A4
XLOO4:  MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $87             * (+LOOP)
        DC.B    '(+LOOP'
        DC.B    $80+')'
        DC.W    XLOOP-$09
XPLOO:  DC.W    2+*
        MOVE.W  (A3)+,D0
        ADD.W   D0,(A7)
        BRA.S   XLOO2

        DC.B    0,$84           * (DO)
        DC.B    '(DO'
        DC.B    $80+')'
        DC.W    XPLOO-$0A
XDO:    DC.W    2+*
        MOVE.L  (A3)+,-(A7)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $85             * DIGIT
        DC.B    'DIGI'
        DC.B    $80+'T'
        DC.W    XDO-7
DIGIT:  DC.W    2+*
        MOVE.W  (A3)+,D1        * Load base into D1
        MOVE.W  (A3),D0         * Load ASCII into D0
        SUB.W   #$30,D0         * '0'
        BCS.S   BADDIG
        CMP.W   #9,D0
        BLE.S   BASECK
        CMP.W   #17,D0
        BLT.S   BADDIG
        DC.W    $0440
        DC.W    $0007
BASECK: CMP.W   D1,D0
        BGE.S   BADDIG
        MOVE.W  D0,(A3)         * Return binary on stack
        MOVE.W  #1,-(A3)        * & gooddigit flag
        BRA.S   DIGIT1
BADDIG: MOVE.W  #0,(A3)
DIGIT1: MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$86           * (FIND)  (2-1)FAILURE
        DC.B    '(FIND'
        DC.B    $80+')'
        DC.W    DIGIT-8
PFIND:  DC.W    2+*
        MOVEQ   #1,D0           * Shift count
        MOVEQ   #7,D5           * Bit pointer
        MOVE.W  (A3)+,A1        * Load trial NFA
        MOVE.W  (A3),A0         * Fixed test ptr
PFIN1:  MOVE.W  A0,A2           * Make work copy test ptr
        MOVE.B  (A1)+,D1        * Read NFA lengthbyte
        MOVE.B  D1,D4           * Make copy of NFA length
        MOVE.W  D4,D3           * Make another copy
        AND.W   #31,D3          * Mask to get count
        ADD.W   A1,D3           * Add count to NFA+1
        ADD.W   #1,D3           *  and find next even..
        AND.W   #$FFFE,D3       * Address is LFA
        MOVE.B  (A2)+,D6
        EOR.B   D6,D4           * Compare length bytes
        AND.B   #63,D4          * 6 lowest bits
        BNE.S   PFIN3           * Branch if lengths differ
PFIN2:  MOVE.B  (A2)+,D2        * Get ASCII text char
        BCLR    D5,D2           * Ignore bit 7...
        MOVE.B  (A1)+,D6
        EOR.B   D6,D2           * Compare NFA char
        ASL.B   D0,D2           * Shift out bit 7 ...
        BNE.S   PFIN3           * And branch if no match
        BCC.S   PFIN2           * or loop till last char
        ADD.W   #4,D3           * Calculate PFA of found word
        MOVE.W  D3,(A3)         * & leave on stack
        AND.W   #255,D1
        MOVE.W  D1,-(A3)        * Leave lengthbyte on stack
        MOVE.W  #1,-(A3)        * Leave found NFA flag
        BRA.S   PFIN4
PFIN3:  MOVE.W  D3,A2           * Put LFA into address reg
        MOVE.W  (A2),A1         * Load linked NFA
        MOVE.W  A1,D6           * So can see if zeros
        BNE.S   PFIN1           *  till exhaust dictionary
        MOVE.W  #0,(A3)         * Leave fail flag
PFIN4:  MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $87             * ENCLOSE
        DC.B    'ENCLOS'
        DC.B    $80+'E'
        DC.W    PFIND-9
ENCL:   DC.W    2+*
        MOVE.W  (A3)+,D0        * Delimiter
        MOVE.W  (A3),A0         * Text address
        CLR.L   D1
        BRA.S   ENCL2
ENCL1:  ADD.W   #1,D1
ENCL2:  CMP.B   0(A0,D1.W),D0
        BEQ.S   ENCL1           * Loop till nondelimit
        MOVE.W  D1,-(A3)        * Save N1
ENCL3:  CMP.B   0(A0,D1.W),D0
        BEQ.S   ENCL6
        CMP.B   #0,0(A0,D1.W)
        BEQ.S   ENCL4           * ASCII 00
        ADD.W   #1,D1
        BRA.S   ENCL3
ENCL4:  CMP.W   (A3),D1         * Just 00 ?
        BNE.S   ENCL5           * Branch if not
        ADD.W   #1,D1           * Enclose 00
        MOVE.W  D1,-(A3)        * Save N2
        BRA.S   ENCL8
ENCL5:  MOVE.W  D1,-(A3)        * Save N2
        BRA.S   ENCL8
ENCL6:  MOVE.W  D1,-(A3)        * Save N2
        ADD.W   #1,D1           * Skip delimiter
ENCL8:  MOVE.W  D1,-(A3)        * Save N3
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $85             * CMOVE
        DC.B    'CMOV'
        DC.B    $80+'E'
        DC.W    ENCL-$0A
CMOVE:  DC.W    2+*
        MOVE.L  #0,A0
        MOVE.L  A0,A1
        MOVE.W  (A3)+,D0
        MOVE.W  (A3)+,A1
        MOVE.W  (A3)+,A0
        CMP.W   A0,A1
        BGT.S   MOVBK
        BRA.S   MOVFW1
MOVFWD: MOVE.B  (A0)+,(A1)+
MOVFW1: DBF     D0,MOVFWD
        BRA.S   CMOVE5
MOVBK:  ADD.W   D0,A0
        ADD.W   D0,A1
        BRA.S   MOVBK2
MOVBK1: MOVE.B  -(A0),-(A1)
MOVBK2: DBF     D0,MOVBK1
CMOVE5: MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$82           * U*
        DC.B    'U'
        DC.B    $80+'*'
        DC.W    CMOVE-8
USTAR:  DC.W    2+*
        MOVE.W  (A3)+,D0
        MULU    (A3)+,D0
        MOVE.L  D0,-(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$82           * U/
        DC.B    'U'
        DC.B    $80+'/'
        DC.W    USTAR-5
USLAS:  DC.W    2+*
        MOVE.W  (A3)+,D1
        MOVE.L  (A3),D0
        DIVU    D1,D0
        SWAP    D0
        MOVE.L  D0,(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $83             * AND
        DC.B    'AN'
        DC.B    $80+'D'
        DC.W    USLAS-5
ANDD:   DC.W    2+*
        MOVE.W  (A3)+,D0
        AND.W   D0,(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$82           * OR
        DC.B    'O'
        DC.B    $80+'R'
        DC.W    ANDD-6
ORR:    DC.W    2+*
        MOVE.W  (A3)+,D0
        OR.W    D0,(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $83             * XOR
        DC.B    'XO'
        DC.B    $80+'R'
        DC.W    ORR-5
XORR:   DC.W    2+*
        MOVE.W  (A3)+,D0
        EOR.W   D0,(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $83             * SP@
        DC.B    'SP'
        DC.B    $80+'@'
        DC.W    XORR-6
SPAT:   DC.W    2+*
        MOVE.W  A3,D0
        MOVE.W  D0,-(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $83             * SP!
        DC.B    'SP'
        DC.B    $80+'!'
        DC.W    SPAT-6
SPSTO:  DC.W    2+*
        MOVE.W  6(A6),A3
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $83             * RP!
        DC.B    'RP'
        DC.B    $80+'!'
        DC.W    SPSTO-6
RPSTO:  DC.W    2+*
        MOVE.W  8(A6),A7
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$82           * ;S
        DC.B    ';'
        DC.B    $80+'S'
        DC.W    RPSTO-6
SEMIS:  DC.W    2+*
        MOVE.W  (A7)+,A4
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $85             * LEAVE
        DC.B    'LEAV'
        DC.B    $80+'E'
        DC.W    SEMIS-5
LEAVE:  DC.W    2+*
        MOVE.W  (A7),2(A7)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$82           * >R
        DC.B    '>'
        DC.B    $80+'R'
        DC.W    LEAVE-8
TOR:    DC.W    2+*
        DC.W    $3F1B
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$82           * R>
        DC.B    'R'
        DC.B    $80+'>'
        DC.W    TOR-5
FROMR:  DC.W    2+*
        MOVE.W  (A7)+,-(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $81             * R
        DC.B    $80+'R'
        DC.W    FROMR-5
RR:     DC.W    2+*
        MOVE.W  (A7),-(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$82           * 0=
        DC.B    '0'
        DC.B    $80+'='
        DC.W    RR-4
ZEQU:   DC.W    2+*
        TST.W   (A3)
        SEQ     1(A3)
        AND.W   #1,(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$82           * 0<
        DC.B    '0'
        DC.B    $80+'<'
        DC.W    ZEQU-5
ZLESS:  DC.W    2+*
        TST.W   (A3)
        SMI     1(A3)
        AND.W   #1,(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $81             * +
        DC.B    $80+'+'
        DC.W    ZLESS-5
PLUS:   DC.W    2+*
        MOVE.W  (A3)+,D0
        ADD.W   D0,(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $85             * MINUS
        DC.B    'MINU'
        DC.B    $80+'S'
        DC.W    PLUS-4
MINUS:  DC.W    2+*
        NEG.W   (A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$82           * D+
        DC.B    'D'
        DC.B    $80+'+'
        DC.W    MINUS-8
DPLUS:  DC.W    2+*
        MOVE.L  (A3)+,D0
        ADD.L   D0,(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$86           * DMINUS
        DC.B    'DMINU'
        DC.B    $80+'S'
        DC.W    DPLUS-5
DMINU:  DC.W    2+*
        NEG.L   (A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$84           * OVER
        DC.B    'OVE'
        DC.B    $80+'R'
        DC.W    DMINU-$09
OVER:   DC.W    2+*
        MOVE.W  2(A3),D0
        MOVE.W  D0,-(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$84           * DROP
        DC.B    'DRO'
        DC.B    $80+'P'
        DC.W    OVER-7
DROP:   DC.W    2+*
        ADDQ.W  #2,A3
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$84           * SWAP
        DC.B    'SWA'
        DC.B    $80+'P'
        DC.W    DROP-7
LSWAP:  DC.W    2+*
        MOVE.W  (A3)+,D0
        MOVE.W  (A3),D1
        MOVE.W  D0,(A3)
        MOVE.W  D1,-(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $83             * DUP
        DC.B    'DU'
        DC.B    $80+'P'
        DC.W    LSWAP-7
DUP:    DC.W    2+*
        MOVE.W  (A3),D0
        MOVE.W  D0,-(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$82           * +!
        DC.B    '+'
        DC.B    $80+'!'
        DC.W    DUP-6
PSTOR:  DC.W    2+*
        MOVE.W  (A3)+,A0
        MOVE.W  (A3)+,D0
        ADD.W   D0,(A0)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$86           * TOGGLE
        DC.B    'TOGGL'
        DC.B    $80+'E'
        DC.W    PSTOR-5
TOGGL:  DC.W    2+*
        MOVE.W  (A3)+,D0
        MOVE.W  (A3)+,A0
        EOR.B   D0,(A0)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $81             * @
        DC.B    $80+'@'
        DC.W    TOGGL-$09
AT:     DC.W    2+*
        MOVE.W  (A3),A0
        MOVE.W  (A0),(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$82           * C@
        DC.B    'C'
        DC.B    $80+'@'
        DC.W    AT-4
CAT:    DC.W    2+*
        MOVE.W  (A3)+,A0
        MOVE.B  (A0),-(A3)
        MOVE.B  #0,-(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $81             * !
        DC.B    $80+'!'
        DC.W    CAT-5
LSTORE: DC.W    2+*
        MOVE.W  (A3)+,A0
        MOVE.B  (A3)+,(A0)+
        MOVE.B  (A3)+,(A0)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$84           * FILL
        DC.B    'FIL'
        DC.B    $80+'L'
        DC.W    LSTORE-4
FILL:   DC.W    2+*
        MOVE.W  (A3)+,D0
        MOVE.W  (A3)+,D1
        MOVE.W  (A3)+,A0
        BRA.S   FILL3
FILL2:  MOVE.B  D0,(A0)+
FILL3:  DBF     D1,FILL2
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$82           * C!
        DC.B    'C'
        DC.B    $80+'!'
        DC.W    FILL-7
CSTOR:  DC.W    2+*
        MOVE.W  (A3)+,A0
        ADD.W   #1,A3
        MOVE.B  (A3)+,(A0)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$82           * C=
        DC.B    'C'
        DC.B    $80+'='
        DC.W    CSTOR-5
CEQU:   DC.W    DOCOL
        DC.W    SUBB
        DC.W    LIT,$00FF
        DC.W    ANDD
        DC.W    ZEQU
        DC.W    SEMIS

        DC.B    0,$84           * S->D
        DC.B    'S->'
        DC.B    $80+'D'
        DC.W    CEQU-5
STOD:   DC.W    2+*
        TST.W   (A3)
        BMI.S   STOD1
        MOVE.W  #0,-(A3)
        BRA.S   STOD2
STOD1:  MOVE.W  #$FFFF,-(A3)
STOD2:  MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$84           * EMIT
        DC.B    'EMI'
        DC.B    $80+'T'
        DC.W    STOD-7
EMIT:   DC.W    2+*
        MOVE.W  (A3)+,D0
        ADD.W   #1,26(A6)
        MOVE.W  64(A6),A0
        JSR     (A0)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $83             * KEY
        DC.B    'KE'
        DC.B    $80+'Y'
        DC.W    EMIT-7
KEY:    DC.W    2+*
        MOVE.W  $42(A6),A0
        JSR     (A0)
        MOVE.W  D0,-(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $89             * ?TERMINAL
        DC.B    '?TERMINA'
        DC.B    $80+'L'
        DC.W    KEY-6
QTERM:  DC.W    2+*
        MOVE.W  $44(A6),A0
        JSR     (A0)
        MOVE.W  D0,-(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$82           * CR
        DC.B    'C'
        DC.B    $80+'R'
        DC.W    QTERM-$0C
CR:     DC.W    2+*
        MOVE.W  #0,26(A6)
        MOVE.W  70(A6),A0
        JSR     (A0)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $85             * (VAR)
        DC.B    '(VAR'
        DC.B    $80+')'
        DC.W    CR-5
        DC.W    2+*
DOVAR:  MOVE.W  A5,-(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $87             * (CONST)
        DC.B    '(CONST'
        DC.B    $80+')'
        DC.W    DOVAR-$0A
        DC.W    2+*
DOCON:  MOVE.W  (A5),-(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$86           * (USER)
        DC.B    '(USER'
        DC.B    $80+')'
        DC.W    DOCON-$0C
        DC.W    2+*
DOUSE:  MOVE.W  (A5),D0
        ADD.W   A6,D0
        MOVE.W  D0,-(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$8E           * (USERCONSTANT)
        DC.B    '(USERCONSTANT'
        DC.B    $80+')'
        DC.W    DOUSE-$0B
        DC.W    2+*
DOUSC:  MOVE.W  (A5),A0
        ADD.W   A6,A0
        MOVE.W  (A0),-(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$86           * (NEST)
        DC.B    '(NEST'
        DC.B    $80+')'
        DC.W    DOUSC-$13
        DC.W    2+*
DOCOL:  MOVE.W  A4,-(A7)
        MOVE.W  A5,A4
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)
*---------------------------------------------------
* CONSTANTS, USER VARIABLES & USER CONSTANTS
*---------------------------------------------------
        DC.B    $81             * 0
        DC.B    $80+'0'
        DC.W    DOCOL-$0B
ZERO:   DC.W    DOCON
        DC.W    0

        DC.B    $81             * 1
        DC.B    $80+'1'
        DC.W    ZERO-4
ONE:    DC.W    DOCON
        DC.W    1

        DC.B    $81             * 2
        DC.B    $80+'2'
        DC.W    ONE-4
TWO:    DC.W    DOCON
        DC.W    2

        DC.B    $81             * 3
        DC.B    $80+'3'
        DC.W    TWO-4
THREE:  DC.W    DOCON
        DC.W    3

        DC.B    0,$82           * BL
        DC.B    'B'
        DC.B    $80+'L'
        DC.W    THREE-4
BL:     DC.W    DOCON
        DC.B    0,' '

        DC.B    $87             * BKSPKEY
        DC.B    'BKSPKE'
        DC.B    $80+'Y'
        DC.W    BL-5
BKSPK:  DC.W    DOUSE
        DC.W    2

        DC.B    0,$82           * S0
        DC.B    'S'
        DC.B    $80+'0'
        DC.W    BKSPK-$0A
SZERO:  DC.W    DOUSE
        DC.W    6

        DC.B    0,$82           * R0
        DC.B    'R'
        DC.B    $80+'0'
        DC.W    SZERO-5
RZERO:  DC.W    DOUSE
        DC.W    8

        DC.B    $83             * TIB
        DC.B    'TI'
        DC.B    $80+'B'
        DC.W    RZERO-5
TIB:    DC.W    DOUSE
        DC.B    0,$0A

        DC.B    $85             * WIDTH
        DC.B    'WIDT'
        DC.B    $80+'H'
        DC.W    TIB-6
WIDTH:  DC.W    DOUSE
        DC.B    0,$0C

        DC.B    $87             * WARNING
        DC.B    'WARNIN'
        DC.B    $80+'G'
        DC.W    WIDTH-8
WARN:   DC.W    DOUSE
        DC.B    0,$0E

        DC.B    $85             * FENCE
        DC.B    'FENC'
        DC.B    $80+'E'
        DC.W    WARN-$0A
FENCE:  DC.W    DOUSE
        DC.B    0,$10

        DC.B    0,$82           * DP
        DC.B    'D'
        DC.B    $80+'P'
        DC.W    FENCE-8
DP:     DC.W    DOUSE
        DC.B    0,$12

        DC.B    0,$88           * VOC-LINK
        DC.B    'VOC-LIN'
        DC.B    $80+'K'
        DC.W    DP-5
VOCL:   DC.W    DOUSE
        DC.B    0,$14

        DC.B    $83             * BLK
        DC.B    'BL'
        DC.B    $80+'K'
        DC.W    VOCL-$0B
LBLK:   DC.W    DOUSE
        DC.B    0,$16

        DC.B    0,$82           * IN
        DC.B    'I'
        DC.B    $80+'N'
        DC.W    LBLK-6
INN:    DC.W    DOUSE
        DC.B    0,$18

        DC.B    $83             * OUT
        DC.B    'OU'
        DC.B    $80+'T'
        DC.W    INN-5
OUTT:   DC.W    DOUSE
        DC.B    0,$1A

        DC.B    $83             * SCR
        DC.B    'SC'
        DC.B    $80+'R'
        DC.W    OUTT-6
SCR:    DC.W    DOUSE
        DC.B    0,$1C

        DC.B    0,$86           * OFFSET
        DC.B    'OFFSE'
        DC.B    $80+'T'
        DC.W    SCR-6
OFSET:  DC.W    DOUSE
        DC.B    0,$1E

        DC.B    $87             * CONTEXT
        DC.B    'CONTEX'
        DC.B    $80+'T'
        DC.W    OFSET-$09
CONT:   DC.W    DOUSE
        DC.B    0,$20

        DC.B    $87             * CURRENT
        DC.B    'CURREN'
        DC.B    $80+'T'
        DC.W    CONT-$0A
CURR:   DC.W    DOUSE
        DC.B    0,$22

        DC.B    $85             * STATE
        DC.B    'STAT'
        DC.B    $80+'E'
        DC.W    CURR-$0A
STATE:  DC.W    DOUSE
        DC.B    0,$24

        DC.B    0,$84           * BASE
        DC.B    'BAS'
        DC.B    $80+'E'
        DC.W    STATE-8
BASE:   DC.W    DOUSE
        DC.B    0,$26

        DC.B    $83             * DPL
        DC.B    'DP'
        DC.B    $80+'L'
        DC.W    BASE-7
DPL:    DC.W    DOUSE
        DC.B    0,$28

        DC.B    $83             * FLD
        DC.B    'FL'
        DC.B    $80+'D'
        DC.W    DPL-6
FLD:    DC.W    DOUSE
        DC.B    0,$2A

        DC.B    $83             * CSP
        DC.B    'CS'
        DC.B    $80+'P'
        DC.W    FLD-6
CSPP:   DC.W    DOUSE
        DC.B    0,$2C

        DC.B    0,$82           * R#
        DC.B    'R'
        DC.B    $80+'#'
        DC.W    CSPP-6
RNUM:   DC.W    DOUSE
        DC.B    0,$2E

        DC.B    $83             * HLD
        DC.B    'HL'
        DC.B    $80+'D'
        DC.W    RNUM-5
HLD:    DC.W    DOUSE
        DC.B    0,$30

        DC.B    $85             * FIRST
        DC.B    'FIRS'
        DC.B    $80+'T'
        DC.W    HLD-6
FIRST:  DC.W    DOUSC
        DC.B    0,$34

        DC.B    $85             * LIMIT
        DC.B    'LIMI'
        DC.B    $80+'T'
        DC.W    FIRST-8
LIMIT:  DC.W    DOUSC
        DC.B    0,$36

        DC.B    $83             * USE
        DC.B    'US'
        DC.B    $80+'E'
        DC.W    LIMIT-8
USE:    DC.W    DOUSE
        DC.B    0,$38

        DC.B    0,$84           * PREV
        DC.B    'PRE'
        DC.B    $80+'V'
        DC.W    USE-6
PREV:   DC.W    DOUSE
        DC.B    0,$3A

        DC.B    $89             * DICTLIMIT
        DC.B    'DICTLIMI'
        DC.B    $80+'T'
        DC.W    PREV-7
DICTL:  DC.W    DOUSE
        DC.B    0,$3C

        DC.B    0,$88           * BKSPEMIT
        DC.B    'BKSPEMI'
        DC.B    $80+'T'
        DC.W    DICTL-$0C
BKSPE:  DC.W    DOUSE
        DC.B    0,$3E

        DC.B    $87             * EMITSUB
        DC.B    'EMITSU'
        DC.B    $80+'B'
        DC.W    BKSPE-$0B
EMITS:  DC.W    DOUSE
        DC.B    0,$40

        DC.B    0,$86           * KEYSUB
        DC.B    'KEYSU'
        DC.B    $80+'B'
        DC.W    EMITS-$0A
KEYSUB: DC.W    DOUSE
        DC.B    0,$42

        DC.B    0,$88           * ?TERMSUB
        DC.B    '?TERMSU'
        DC.B    $80+'B'
        DC.W    KEYSUB-$09
QTERMS: DC.W    DOUSE
        DC.B    0,$44

        DC.B    $85             * CRSUB
        DC.B    'CRSU'
        DC.B    $80+'B'
        DC.W    QTERMS-$0B
CRSUB:  DC.W    DOUSE
        DC.B    0,$46

        DC.B    0,$86           * R/WSUB
        DC.B    'R/WSU'
        DC.B    $80+'B'
        DC.W    CRSUB-8
RSLWS:  DC.W    DOUSE
        DC.B    0,$48

        DC.B    $85             * B/BUF
        DC.B    'B/BU'
        DC.B    $80+'F'
        DC.W    RSLWS-$09
BBUF:   DC.W    DOUSC
        DC.B    0,$4A

        DC.B    $85             * B/SCR
        DC.B    'B/SC'
        DC.B    $80+'R'
        DC.W    BBUF-8
BSCR:   DC.W    DOUSC
        DC.B    0,$4C

        DC.B    $83             * C/L
        DC.B    'C/'
        DC.B    $80+'L'
        DC.W    BSCR-8
CSLL:   DC.W    DOUSC
        DC.B    0,$4E

*---------------------------------------------------
* HIGH-LEVEL FORTH KERNEL WORDS
*---------------------------------------------------
        DC.B    0,$82           * 1+
        DC.B    '1'
        DC.B    $80+'+'
        DC.W    CSLL-6
ONEP:   DC.W    DOCOL,ONE,PLUS,SEMIS

        DC.B    0,$82           * 2+
        DC.B    '2'
        DC.B    $80+'+'
        DC.W    ONEP-5
TWOP:   DC.W    DOCOL,TWO,PLUS,SEMIS

        DC.B    0,$84           * HERE
        DC.B    'HER'
        DC.B    $80+'E'
        DC.W    TWOP-5
HERE:   DC.W    DOCOL,DP,AT,SEMIS

        DC.B    $85             * ALLOT
        DC.B    'ALLO'
        DC.B    $80+'T'
        DC.W    HERE-7
ALLOT:  DC.W    DOCOL,DP,PSTOR,SEMIS

        DC.B    $81             * ,
        DC.B    $80+','
        DC.W    ALLOT-8
COMMA:  DC.W    DOCOL,HERE,LSTORE,TWO,ALLOT,SEMIS

        DC.B    0,$82           * C,
        DC.B    'C'
        DC.B    $80+','
        DC.W    COMMA-4
CCOMM:  DC.W    DOCOL,HERE,CSTOR,ONE,ALLOT,SEMIS

        DC.B    $81             * -
        DC.B    $80+'-'
        DC.W    CCOMM-5
SUBB:   DC.W    DOCOL,MINUS,PLUS,SEMIS

        DC.B    $81             * =
        DC.B    $80+'='
        DC.W    SUBB-4
EQUAL:  DC.W    DOCOL,SUBB,ZEQU,SEMIS

        DC.B    $81             * <
        DC.B    $80+'<'
        DC.W    EQUAL-4
LESS:   DC.W    DOCOL,SUBB,ZLESS,SEMIS

        DC.B    $81             * >
        DC.B    $80+'>'
        DC.W    LESS-4
GREAT:  DC.W    DOCOL,LSWAP,LESS,SEMIS

        DC.B    $83             * ROT
        DC.B    'RO'
        DC.B    $80+'T'
        DC.W    GREAT-4
ROT:    DC.W    DOCOL,TOR,LSWAP,FROMR,LSWAP,SEMIS

        DC.B    $85             * SPACE
        DC.B    'SPAC'
        DC.B    $80+'E'
        DC.W    ROT-6
SPACE:  DC.W    DOCOL,BL,EMIT,SEMIS

        DC.B    0,$84           * -DUP
        DC.B    '-DU'
        DC.B    $80+'P'
        DC.W    SPACE-8
DDUP:   DC.W    DOCOL,DUP,ZBRAN,DDUP1-*,DUP
DDUP1:  DC.W    SEMIS

        DC.B    0,$88           * TRAVERSE
        DC.B    'TRAVERS'
        DC.B    $80+'E'
        DC.W    DDUP-7
TRAV:   DC.W    DOCOL,LSWAP
TRAV1:  DC.W    OVER,PLUS,LIT,$7F,OVER,CAT,LESS,ZBRAN,TRAV1-*,LSWAP,DROP,SEMIS

        DC.B    0,$86           * LATEST
        DC.B    'LATES'
        DC.B    $80+'T'
        DC.W    TRAV-$0B
LATES:  DC.W    DOCOL,CURR,AT,AT,SEMIS

        DC.B    $83             * LFA
        DC.B    'LF'
        DC.B    $80+'A'
        DC.W    LATES-$09
LFA:    DC.W    DOCOL,LIT,4,SUBB,SEMIS

        DC.B    $83             * CFA
        DC.B    'CF'
        DC.B    $80+'A'
        DC.W    LFA-6
CFA:    DC.W    DOCOL,TWO,SUBB,SEMIS

        DC.B    $83             * NFA
        DC.B    'NF'
        DC.B    $80+'A'
        DC.W    CFA-6
NFA:    DC.W    DOCOL,LIT,5,SUBB,LIT,0-1,TRAV,SEMIS

        DC.B    $83             * PFA
        DC.B    'PF'
        DC.B    $80+'A'
        DC.W    NFA-6
PFA:    DC.W    DOCOL,ONE,TRAV,LIT,5,PLUS,SEMIS

        DC.B    0,$84           * !CSP
        DC.B    '!CS'
        DC.B    $80+'P'
        DC.W    PFA-6
SCSP:   DC.W    DOCOL,SPAT,CSPP,LSTORE,SEMIS

        DC.B    0,$86           * ?ERROR
        DC.B    '?ERRO'
        DC.B    $80+'R'
        DC.W    SCSP-7
QERR:   DC.W    DOCOL,LSWAP,ZBRAN,QERR1-*,ERROR,BRAN,QERR2-*
QERR1:  DC.W    DROP
QERR2:  DC.W    SEMIS

        DC.B    $85             * ?COMP
        DC.B    '?COM'
        DC.B    $80+'P'
        DC.W    QERR-$09
QCOMP:  DC.W    DOCOL,STATE,AT,ZEQU,LIT,$11,QERR,SEMIS

        DC.B    $85             * ?EXEC
        DC.B    '?EXE'
        DC.B    $80+'C'
        DC.W    QCOMP-8
QEXEC:  DC.W    DOCOL,STATE,AT,LIT,$12,QERR,SEMIS

        DC.B    0,$86           * ?PAIRS
        DC.B    '?PAIR'
        DC.B    $80+'S'
        DC.W    QEXEC-8
QPAIR:  DC.W    DOCOL,SUBB,LIT,$13,QERR,SEMIS

        DC.B    0,$84           * ?CSP
        DC.B    '?CS'
        DC.B    $80+'P'
        DC.W    QPAIR-$09
QCSP:   DC.W    DOCOL,SPAT,CSPP,AT,SUBB,LIT,$14,QERR,SEMIS

        DC.B    0,$88           * ?LOADING
        DC.B    '?LOADIN'
        DC.B    $80+'G'
        DC.W    QCSP-7
QLOAD:  DC.W    DOCOL,LBLK,AT,ZEQU,LIT,$16,QERR,SEMIS

        DC.B    $87             * COMPILE
        DC.B    'COMPIL'
        DC.B    $80+'E'
        DC.W    QLOAD-$0B
COMP:   DC.W    DOCOL,QCOMP,FROMR,DUP,TWOP,TOR,AT,COMMA,SEMIS

        DC.B    $C1             * [
        DC.B    $80+'['
        DC.W    COMP-$0A
LBRAC:  DC.W    DOCOL,ZERO,STATE,LSTORE,SEMIS

        DC.B    $81             * ]
        DC.B    $80+']'
        DC.W    LBRAC-4
RBRAC:  DC.W    DOCOL,LIT,$C0,STATE,LSTORE,SEMIS

        DC.B    0,$86           * SMUDGE
        DC.B    'SMUDG'
        DC.B    $80+'E'
        DC.W    RBRAC-4
SMUDG:  DC.W    DOCOL,LATES,LIT,$20,TOGGL,SEMIS

        DC.B    $83             * HEX
        DC.B    'HE'
        DC.B    $80+'X'
        DC.W    SMUDG-$09
HEX:    DC.W    DOCOL,LIT,$10,BASE,LSTORE,SEMIS

        DC.B    $87             * DECIMAL
        DC.B    'DECIMA'
        DC.B    $80+'L'
        DC.W    HEX-6
DEC:    DC.W    DOCOL,LIT,$0A,BASE,LSTORE,SEMIS

        DC.B    $87             * (;CODE)
        DC.B    '(;CODE'
        DC.B    $80+')'
        DC.W    DEC-$0A
PSCOD:  DC.W    DOCOL,FROMR,LATES,PFA,CFA,LSTORE,SEMIS

        DC.B    $85             * COUNT
        DC.B    'COUN'
        DC.B    $80+'T'
        DC.W    PSCOD-$0A
COUNT:  DC.W    DOCOL,DUP,ONEP,LSWAP,CAT,SEMIS

        DC.B    0,$84           * TYPE
        DC.B    'TYP'
        DC.B    $80+'E'
        DC.W    COUNT-8
TYPE:   DC.W    DOCOL,DDUP,ZBRAN,TYPE1-*,OVER,PLUS,LSWAP,XDO
TYPE2:  DC.W    RR,CAT,EMIT,XLOOP,TYPE2-*,BRAN,TYPE3-*
TYPE1:  DC.W    DROP
TYPE3:  DC.W    SEMIS

        DC.B    $89             * -TRAILING
        DC.B    '-TRAILIN'
        DC.B    $80+'G'
        DC.W    TYPE-7
DTRAI:  DC.W    DOCOL,DUP,ZERO,XDO
DTRA1:  DC.W    OVER,OVER,PLUS,ONE,SUBB,CAT,BL,SUBB,ZBRAN,DTRA2-*,LEAVE,BRAN,DTRA3-*
DTRA2:  DC.W    ONE,SUBB
DTRA3:  DC.W    XLOOP,DTRA1-*,SEMIS

        DC.B    0,$84           * (.")
        DC.B    '(."'
        DC.B    $80+')'
        DC.W    DTRAI-$0C
PDOTQ:  DC.W    DOCOL,RR,COUNT,DUP,TWOP,LIT,$FFFE,ANDD,FROMR,PLUS,TOR,TYPE,SEMIS

        DC.B    0,$86           * EXPECT
        DC.B    'EXPEC'
        DC.B    $80+'T'
        DC.W    PDOTQ-7
EXPEC:  DC.W    DOCOL,OVER,PLUS,OVER,XDO
EXPE1:  DC.W    KEY,DUP,BKSPK,AT,CEQU,ZBRAN,EXPE2-*,DROP,BKSPE,AT,OVER,RR,EQUAL
        DC.W    DUP,FROMR,TWO,SUBB,PLUS,TOR,SUBB,BRAN,EXPE3-*
EXPE2:  DC.W    DUP,LIT,$0D,CEQU,ZBRAN,EXPE4-*,LEAVE,DROP,BL,ZERO,BRAN,EXPE5-*
EXPE4:  DC.W    DUP
EXPE5:  DC.W    RR,CSTOR,ZERO,RR,ONEP,CSTOR
EXPE3:  DC.W    EMIT,XLOOP,EXPE1-*,DROP,SEMIS

        DC.B    $85             * QUERY
        DC.B    'QUER'
        DC.B    $80+'Y'
        DC.W    EXPEC-$09
QUERY:  DC.W    DOCOL,TIB,AT,LIT,$50,EXPEC,ZERO,INN,LSTORE,SEMIS

        DC.B    $C1             * 0 (NULL)
        DC.B    $80
        DC.W    QUERY-8
NULL:   DC.W    DOCOL,LBLK,AT,ZBRAN,NULL1-*,ONE,LBLK,PSTOR,ZERO,INN,LSTORE
        DC.W    LBLK,AT,BSCR,ONE,SUBB,ANDD,ZEQU,ZBRAN,NULL2-*,QEXEC,FROMR,DROP
NULL2:  DC.W    BRAN,NULL3-*
NULL1:  DC.W    FROMR,DROP
NULL3:  DC.W    SEMIS

        DC.B    $85             * ERASE
        DC.B    'ERAS'
        DC.B    $80+'E'
        DC.W    NULL-4
ERASEE: DC.W    DOCOL,ZERO,FILL,SEMIS

        DC.B    0,$86           * BLANKS
        DC.B    'BLANK'
        DC.B    $80+'S'
        DC.W    ERASEE-8
BLANK:  DC.W    DOCOL,BL,FILL,SEMIS

        DC.B    0,$84           * HOLD
        DC.B    'HOL'
        DC.B    $80+'D'
        DC.W    BLANK-$09
HOLD:   DC.W    DOCOL,LIT,0-1,HLD,PSTOR,HLD,AT,CSTOR,SEMIS

        DC.B    $83             * PAD
        DC.B    'PA'
        DC.B    $80+'D'
        DC.W    HOLD-7
PAD:    DC.W    DOCOL,HERE,LIT,$44,PLUS,SEMIS

        DC.B    0,$84           * WORD
        DC.B    'WOR'
        DC.B    $80+'D'
        DC.W    PAD-6
WORD:   DC.W    DOCOL,LBLK,AT,ZBRAN,WORD1-*,LBLK,AT,BLOCK,BRAN,WORD2-*
WORD1:  DC.W    TIB,AT
WORD2:  DC.W    INN,AT,PLUS,LSWAP,ENCL,HERE,LIT,$22,BLANK,INN,PSTOR,OVER,SUBB
        DC.W    TOR,RR,HERE,CSTOR,PLUS,HERE,ONEP,FROMR,CMOVE,SEMIS

        DC.B    0,$88           * (NUMBER)
        DC.B    '(NUMBER'
        DC.B    $80+')'
        DC.W    WORD-7
PNUMB:  DC.W    DOCOL
PNUM1:  DC.W    ONEP,DUP,TOR,CAT,BASE,AT,DIGIT,ZBRAN,PNUM2-*,LSWAP,BASE,AT,USTAR
        DC.W    DROP,ROT,BASE,AT,USTAR,DPLUS,DPL,AT,ONEP,ZBRAN,PNUM3-*,ONE,DPL,PSTOR
PNUM3:  DC.W    FROMR,BRAN,PNUM1-*
PNUM2:  DC.W    FROMR,SEMIS

        DC.B    0,$86           * NUMBER
        DC.B    'NUMBE'
        DC.B    $80+'R'
        DC.W    PNUMB-$0B
NUMB:   DC.W    DOCOL,ZERO,ZERO,ROT,DUP,ONEP,CAT,LIT,$2D,EQUAL,DUP,TOR,PLUS,LIT,0-1
NUMB1:  DC.W    DPL,LSTORE,PNUMB,DUP,CAT,BL,SUBB,ZBRAN,NUMB2-*,DUP,CAT,LIT,$2E
        DC.W    SUBB,ZERO,QERR,ZERO,BRAN,NUMB1-*
NUMB2:  DC.W    DROP,FROMR,ZBRAN,NUMB3-*,DMINU
NUMB3:  DC.W    SEMIS

        DC.B    $85             * -FIND
        DC.B    '-FIN'
        DC.B    $80+'D'
        DC.W    NUMB-$09
DFIND:  DC.W    DOCOL,BL,WORD,HERE,CONT,AT,AT,PFIND,DUP,ZEQU,ZBRAN,DFIN1-*
        DC.W    DROP,HERE,LATES,PFIND
DFIN1:  DC.W    SEMIS

        DC.B    $85             * ERROR
        DC.B    'ERRO'
        DC.B    $80+'R'
        DC.W    DFIND-8
ERROR:  DC.W    DOCOL,WARN,AT,ZLESS,ZBRAN,ERRO1-*,ABORT
ERRO1:  DC.W    HERE,COUNT,TYPE,PDOTQ
        DC.B    3
        DC.B    '  ?'
        DC.W    MESS,SPSTO,INN,AT,LBLK,AT,QUIT,SEMIS

        DC.B    $83             * MIN
        DC.B    'MI'
        DC.B    $80+'N'
        DC.W    ERROR-8
LMIN:   DC.W    DOCOL,OVER,OVER,GREAT,ZBRAN,MIN1-*,LSWAP
MIN1:   DC.W    DROP,SEMIS

        DC.B    $83             * ID.
        DC.B    'ID'
        DC.B    $80+'.'
        DC.W    LMIN-6
IDDOT:  DC.W    DOCOL,PAD,LIT,$20,LIT,$5F,FILL,DUP,PFA,LFA,OVER,SUBB,PAD,LSWAP
        DC.W    CMOVE,PAD,COUNT,LIT,$001F,ANDD,TYPE,SPACE,SEMIS

        DC.B    0,$86           * CREATE
        DC.B    'CREAT'
        DC.B    $80+'E'
        DC.W    IDDOT-6
CREAT:  DC.W    DOCOL,DICTL,AT,HERE,LIT,$30,PLUS,LESS,TWO,QERR,DFIND,ZBRAN,CREA1-*
        DC.W    DROP,NFA,IDDOT,LIT,4,MESS,SPACE
CREA1:  DC.W    HERE,DUP,CAT,XORR,ONE,ANDD,ZEQU,ZBRAN,CREA2-*,HERE,DUP,DUP,ONEP
        DC.W    OVER,CAT,ONEP,CMOVE,ZERO,LSWAP,CSTOR,ONE,ALLOT
CREA2:  DC.W    HERE,DUP,CAT,WIDTH,AT,LMIN,ONEP,ALLOT,DUP,LIT,$A0,TOGGL,HERE,ONE
        DC.W    SUBB,LIT,$80,TOGGL,LATES,COMMA,CURR,AT,LSTORE,HERE,TWOP,COMMA,SEMIS

        DC.B    $C1             * :
        DC.B    $80+':'
        DC.W    CREAT-$09
COLON:  DC.W    DOCOL,QEXEC,SCSP,CURR,AT,CONT,LSTORE,CREAT,RBRAC,LIT,0-2
        DC.W    DP,PSTOR,COMP,DOCOL,SEMIS

        DC.B    $85             * !CODE
        DC.B    '!COD'
        DC.B    $80+'E'
        DC.W    COLON-4
SCODE:  DC.W    DOCOL,CREAT,SMUDG,LATES,PFA,CFA,LSTORE,COMMA,SEMIS

        DC.B    0,$88           * CONSTANT
        DC.B    'CONSTAN'
        DC.B    $80+'T'
        DC.W    SCODE-8
CONST:  DC.W    DOCOL,LIT,DOCON,SCODE,SEMIS

        DC.B    0,$88           * VARIABLE
        DC.B    'VARIABL'
        DC.B    $80+'E'
        DC.W    CONST-$0B
VARIA:  DC.W    DOCOL,LIT,DOVAR,SCODE,SEMIS

        DC.B    0,$84           * USER
        DC.B    'USE'
        DC.B    $80+'R'
        DC.W    VARIA-$0B
USER:   DC.W    DOCOL,LIT,DOUSE,SCODE,SEMIS

        DC.B    $87             * <BUILDS
        DC.B    '<BUILD'
        DC.B    $80+'S'
        DC.W    USER-7
BUILD:  DC.W    DOCOL,ZERO,CONST,SEMIS

        DC.B    $85             * DOES>
        DC.B    'DOES'
        DC.B    $80+'>'
        DC.W    BUILD-$0A
DOES:   DC.W    DOCOL,FROMR,LATES,PFA,LSTORE,PSCOD
DODOE:  MOVE.W  A4,-(A7)
        MOVE.W  (A5)+,A4
        MOVE.W  A5,-(A3)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    $C7             * LITERAL
        DC.B    'LITERA'
        DC.B    $80+'L'
        DC.W    DOES-$08
LITER:  DC.W    DOCOL,STATE,AT,ZBRAN,LITE1-*,COMP,LIT,COMMA
LITE1:  DC.W    SEMIS

        DC.B    0,$C8           * DLITERAL
        DC.B    'DLITERA'
        DC.B    $80+'L'
        DC.W    LITER-$0A
DLITE:  DC.W    DOCOL,STATE,AT,ZBRAN,DLIT1-*,LSWAP,LITER,LITER
DLIT1:  DC.W    SEMIS

        DC.B    0,$86           * ?STACK
        DC.B    '?STAC'
        DC.B    $80+'K'
        DC.W    DLITE-$0B
QSTAC:  DC.W    DOCOL,SZERO,AT,DUP,SPAT,LESS,ONE,QERR,LIT,$100,PLUS,SPAT,LESS
        DC.W    LIT,7,QERR,SEMIS

        DC.B    $89             * INTERPRET
        DC.B    'INTERPRE'
        DC.B    $80+'T'
        DC.W    QSTAC-$09
INTER:  DC.W    DOCOL
INTE1:  DC.W    DFIND,ZBRAN,INTE2-*,STATE,AT,LESS,ZBRAN,INTE3-*,CFA,COMMA,BRAN,INTE4-*
INTE3:  DC.W    CFA,EXEC
INTE4:  DC.W    QSTAC,BRAN,INTE5-*
INTE2:  DC.W    HERE,NUMB,DPL,AT,ONEP,ZBRAN,INTE6-*,DLITE,BRAN,INTE7-*
INTE6:  DC.W    DROP,LITER
INTE7:  DC.W    QSTAC
INTE5:  DC.W    BRAN,INTE1-*,SEMIS

        DC.B    0,$8A           * VOCABULARY
        DC.B    'VOCABULAR'
        DC.B    $80+'Y'
        DC.W    INTER-$0C
VOCAB:  DC.W    DOCOL,BUILD,LIT,$81A0,COMMA,CURR,AT,CFA,COMMA,HERE,VOCL,AT
        DC.W    COMMA,VOCL,LSTORE,DOES
DOVOC:  DC.W    TWOP,CONT,LSTORE,SEMIS

        DC.B    $C5             * FORTH
        DC.B    'FORT'
        DC.B    $80+'H'
        DC.W    VOCAB-$0D
FORTH:  DC.W    DODOE,DOVOC,$81A0
        DC.W    DR0-6
VCLINK: DC.W    0000

        DC.B    $8B             * DEFINITIONS
        DC.B    'DEFINITION'
        DC.B    $80+'S'
        DC.W    FORTH-8
DEFIN:  DC.W    DOCOL,CONT,AT,CURR,LSTORE,SEMIS

        DC.B    0,$84           * QUIT
        DC.B    'QUI'
        DC.B    $80+'T'
        DC.W    DEFIN-$0E
QUIT:   DC.W    DOCOL,ZERO,LBLK,LSTORE,LBRAC
QUIT1:  DC.W    RPSTO,CR,QUERY,INTER,STATE,AT,ZEQU,ZBRAN,QUIT2-*,PDOTQ
        DC.B    5
        DC.B    '   OK'
QUIT2:  DC.W    BRAN,QUIT1-*,SEMIS

        DC.B    $85             * ABORT
        DC.B    'ABOR'
        DC.B    $80+'T'
        DC.W    QUIT-7
ABORT:  DC.W    DOCOL,SPSTO,DEC,CR,PDOTQ
        DC.B    $1B
        DC.B    '68000 fig-FORTH rosco_m68k '
        DC.W    FORTH,DEFIN,DR0,QUIT,SEMIS

        DC.B    $C1             * ;
        DC.B    $80+';'
        DC.W    ABORT-8
SEMI:   DC.W    DOCOL,QCSP,COMP,SEMIS,SMUDG,LBRAC,SEMIS

        DC.B    0,$C2           * ."
        DC.B    '.'
        DC.B    $80+'"'
        DC.W    SEMI-4
DOTQ:   DC.W    DOCOL,LIT,$22,STATE,AT,ZBRAN,DOTQ1-*,COMP,PDOTQ,WORD,HERE,CAT
        DC.W    TWOP,LIT,$FFFE,ANDD,ALLOT,BRAN,DOTQ2-*
DOTQ1:  DC.W    WORD,HERE,COUNT,TYPE
DOTQ2:  DC.W    SEMIS

        DC.B    $C1             * (
        DC.B    $80+'('
        DC.W    DOTQ-5
LBRA:   DC.W    DOCOL,LIT
        DC.B    0,')'
        DC.W    WORD,SEMIS

        DC.B    $89             * IMMEDIATE
        DC.B    'IMMEDIAT'
        DC.B    $80+'E'
        DC.W    LBRA-4
IMMED:  DC.W    DOCOL,LATES,LIT,$40,TOGGL,SEMIS

        DC.B    $C9             * [COMPILE]
        DC.B    '[COMPILE'
        DC.B    $80+']'
        DC.W    IMMED-$0C
BCOMP:  DC.W    DOCOL,DFIND,ZEQU,ZERO,QERR,DROP,CFA,COMMA,SEMIS

        DC.B    $C1             * '
        DC.B    $A7
        DC.W    BCOMP-$0C
TICK:   DC.W    DOCOL,DFIND,ZEQU,ZERO,QERR,DROP,LITER,SEMIS

        DC.B    0,$86           * FORGET
        DC.B    'FORGE'
        DC.B    $80+'T'
        DC.W    TICK-4
FORG:   DC.W    DOCOL,CURR,AT,CONT,AT,SUBB,LIT,$18,QERR,TICK,DUP,FENCE,AT,LESS
        DC.W    LIT,$15,QERR,DUP,NFA,DP,LSTORE,LFA,AT,CURR,AT,LSTORE,SEMIS

        DC.B    0,$84           * BACK
        DC.B    'BAC'
        DC.B    $80+'K'
        DC.W    FORG-$09
BACK:   DC.W    DOCOL,HERE,SUBB,COMMA,SEMIS

        DC.B    $C5             * BEGIN
        DC.B    'BEGI'
        DC.B    $80+'N'
        DC.W    BACK-7
BEGIN:  DC.W    DOCOL,QCOMP,HERE,ONE,SEMIS

        DC.B    $C5             * ENDIF
        DC.B    'ENDI'
        DC.B    $80+'F'
        DC.W    BEGIN-8
ENDIFF: DC.W    DOCOL,QCOMP,TWO,QPAIR,HERE,OVER,SUBB,LSWAP,LSTORE,SEMIS

        DC.B    0,$C4           * THEN
        DC.B    'THE'
        DC.B    $80+'N'
        DC.W    ENDIFF-8
THEN:   DC.W    DOCOL,ENDIFF,SEMIS

        DC.B    0,$C2           * DO
        DC.B    'D'
        DC.B    $80+'O'
        DC.W    THEN-7
DO:     DC.W    DOCOL,COMP,XDO,HERE,THREE,SEMIS

        DC.B    0,$C4           * LOOP
        DC.B    'LOO'
        DC.B    $80+'P'
        DC.W    DO-5
LOOP:   DC.W    DOCOL,THREE,QPAIR,COMP,XLOOP,BACK,SEMIS

        DC.B    $C5             * +LOOP
        DC.B    '+LOO'
        DC.B    $80+'P'
        DC.W    LOOP-7
PLOOP:  DC.W    DOCOL,THREE,QPAIR,COMP,XPLOO,BACK,SEMIS

        DC.B    $C5             * UNTIL
        DC.B    'UNTI'
        DC.B    $80+'L'
        DC.W    PLOOP-8
UNTIL:  DC.W    DOCOL,ONE,QPAIR,COMP,ZBRAN,BACK,SEMIS

        DC.B    $C3             * END
        DC.B    'EN'
        DC.B    $80+'D'
        DC.W    UNTIL-8
ENDD:   DC.W    DOCOL,UNTIL,SEMIS

        DC.B    $C5             * AGAIN
        DC.B    'AGAI'
        DC.B    $80+'N'
        DC.W    ENDD-6
AGAIN:  DC.W    DOCOL,ONE,QPAIR,COMP,BRAN,BACK,SEMIS

        DC.B    0,$C6           * REPEAT
        DC.B    'REPEA'
        DC.B    $80+'T'
        DC.W    AGAIN-8
REPEA:  DC.W    DOCOL,TOR,TOR,AGAIN,FROMR,FROMR,TWO,SUBB,ENDIFF,SEMIS

        DC.B    0,$C2           * IF
        DC.B    'I'
        DC.B    $80+'F'
        DC.W    REPEA-$09
IFF:    DC.W    DOCOL,COMP,ZBRAN,HERE,ZERO,COMMA,TWO,SEMIS

        DC.B    0,$C4           * ELSE
        DC.B    'ELS'
        DC.B    $80+'E'
        DC.W    IFF-5
ELSEE:  DC.W    DOCOL,TWO,QPAIR,COMP,BRAN,HERE,ZERO,COMMA,LSWAP,TWO,ENDIFF,TWO,SEMIS

        DC.B    $C5             * WHILE
        DC.B    'WHIL'
        DC.B    $80+'E'
        DC.W    ELSEE-7
WHILE:  DC.W    DOCOL,IFF,TWOP,SEMIS

        DC.B    0,$82           * +-
        DC.B    '+'
        DC.B    $80+'-'
        DC.W    WHILE-8
PM:     DC.W    DOCOL,ZLESS,ZBRAN,PM1-*,MINUS
PM1:    DC.W    SEMIS

        DC.B    $83             * D+-
        DC.B    'D+'
        DC.B    $80+'-'
        DC.W    PM-5
DPM:    DC.W    DOCOL,ZLESS,ZBRAN,DPM1-*,DMINU
DPM1:   DC.W    SEMIS

        DC.B    $83             * ABS
        DC.B    'AB'
        DC.B    $80+'S'
        DC.W    DPM-6
LABS:   DC.W    DOCOL,DUP,PM,SEMIS

        DC.B    0,$84           * DABS
        DC.B    'DAB'
        DC.B    $80+'S'
        DC.W    LABS-6
DABS:   DC.W    DOCOL,DUP,DPM,SEMIS

        DC.B    $83             * MAX
        DC.B    'MA'
        DC.B    $80+'X'
        DC.W    DABS-7
LMAX:   DC.W    DOCOL,OVER,OVER,LESS,ZBRAN,MAX1-*,LSWAP
MAX1:   DC.W    DROP,SEMIS

        DC.B    0,$82           * M*
        DC.B    'M'
        DC.B    $80+'*'
        DC.W    LMAX-6
MSTAR:  DC.W    DOCOL,OVER,OVER,XORR,TOR,LABS,LSWAP,LABS,USTAR,FROMR,DPM,SEMIS

        DC.B    0,$82           * M/
        DC.B    'M'
        DC.B    $80+'/'
        DC.W    MSTAR-5
MSLAS:  DC.W    DOCOL,OVER,TOR,TOR,DABS,RR,LABS,USLAS,FROMR,RR,XORR,PM,LSWAP,FROMR,PM,LSWAP,SEMIS

        DC.B    $81             * *
        DC.B    $80+'*'
        DC.W    MSLAS-5
STAR:   DC.W    DOCOL,USTAR,DROP,SEMIS

        DC.B    0,$84           * /MOD
        DC.B    '/MO'
        DC.B    $80+'D'
        DC.W    STAR-4
SLMOD:  DC.W    DOCOL,TOR,STOD,FROMR,MSLAS,SEMIS

        DC.B    $81             * /
        DC.B    $80+'/'
        DC.W    SLMOD-7
SLASH:  DC.W    DOCOL,SLMOD,LSWAP,DROP,SEMIS

        DC.B    $83             * MOD
        DC.B    'MO'
        DC.B    $80+'D'
        DC.W    SLASH-4
MODD:   DC.W    DOCOL,SLMOD,DROP,SEMIS

        DC.B    $85             * */MOD
        DC.B    '*/MO'
        DC.B    $80+'D'
        DC.W    MODD-6
SSMOD:  DC.W    DOCOL,TOR,MSTAR,FROMR,MSLAS,SEMIS

        DC.B    0,$82           * */
        DC.B    '*'
        DC.B    $80+'/'
        DC.W    SSMOD-8
SSLA:   DC.W    DOCOL,SSMOD,LSWAP,DROP,SEMIS

        DC.B    $85             * M/MOD
        DC.B    'M/MO'
        DC.B    $80+'D'
        DC.W    SSLA-5
MSMOD:  DC.W    DOCOL,TOR,ZERO,RR,USLAS,FROMR,LSWAP,TOR,USLAS,FROMR,SEMIS

        DC.B    0,$86           * SPACES
        DC.B    'SPACE'
        DC.B    $80+'S'
        DC.W    MSMOD-8
SPACS:  DC.W    DOCOL,ZERO,LMAX,DDUP,ZBRAN,SPAX1-*,ZERO,XDO
SPAX2:  DC.W    SPACE,XLOOP,SPAX2-*
SPAX1:  DC.W    SEMIS

        DC.B    0,$82           * <#
        DC.B    '<'
        DC.B    $80+'#'
        DC.W    SPACS-$09
BDIGS:  DC.W    DOCOL,PAD,HLD,LSTORE,SEMIS

        DC.B    0,$82           * #>
        DC.B    '#'
        DC.B    $80+'>'
        DC.W    BDIGS-5
EDIGS:  DC.W    DOCOL,DROP,DROP,HLD,AT,PAD,OVER,SUBB,SEMIS

        DC.B    0,$84           * SIGN
        DC.B    'SIG'
        DC.B    $80+'N'
        DC.W    EDIGS-5
SIGN:   DC.W    DOCOL,ROT,ZLESS,ZBRAN,SIGN1-*,LIT,$2D,HOLD
SIGN1:  DC.W    SEMIS

        DC.B    $81             * #
        DC.B    $80+'#'
        DC.W    SIGN-7
DIG:    DC.W    DOCOL,BASE,AT,MSMOD,ROT,LIT,9,OVER,LESS,ZBRAN,DIG1-*,LIT,7,PLUS
DIG1:   DC.W    LIT,$30,PLUS,HOLD,SEMIS

        DC.B    0,$82           * #S
        DC.B    '#'
        DC.B    $80+'S'
        DC.W    DIG-4
DIGS:   DC.W    DOCOL
DIGS1:  DC.W    DIG,OVER,OVER,ORR,ZEQU,ZBRAN,DIGS1-*,SEMIS

        DC.B    $83             * D.R
        DC.B    'D.'
        DC.B    $80+'R'
        DC.W    DIGS-5
DDOTR:  DC.W    DOCOL,TOR,LSWAP,OVER,DABS,BDIGS,DIGS,SIGN,EDIGS,FROMR,OVER,SUBB,SPACS,TYPE,SEMIS

        DC.B    0,$82           * D.
        DC.B    'D'
        DC.B    $80+'.'
        DC.W    DDOTR-6
DDOT:   DC.W    DOCOL,ZERO,DDOTR,SPACE,SEMIS

        DC.B    0,$82           * .R
        DC.B    '.'
        DC.B    $80+'R'
        DC.W    DDOT-5
DOTR:   DC.W    DOCOL,TOR,STOD,FROMR,DDOTR,SEMIS

        DC.B    $81             * .
        DC.B    $80+'.'
        DC.W    DOTR-5
DOT:    DC.W    DOCOL,STOD,DDOT,SEMIS

        DC.B    $81             * ?
        DC.B    $80+'?'
        DC.W    DOT-4
QUES:   DC.W    DOCOL,AT,DOT,SEMIS

        DC.B    $85             * VLIST
        DC.B    'VLIS'
        DC.B    $80+'T'
        DC.W    QUES-4
VLIST:  DC.W    DOCOL,LIT,$80,OUTT,LSTORE,CONT,AT,AT
VLIS1:  DC.W    OUTT,AT,CSLL,GREAT,ZBRAN,VLIS2-*,CR,LIT,$0E,OUTT,LSTORE
VLIS2:  DC.W    DUP,IDDOT,SPACE,SPACE,PFA,LFA,AT,DUP,ZEQU,QTERM,ORR,ZBRAN,VLIS1-*,DROP,SEMIS

*---------------------------------------------------
* DISK INTERFACE HIGH-LEVEL ROUTINES
*---------------------------------------------------
        DC.B    0,$84           * +BUF
        DC.B    '+BU'
        DC.B    $80+'F'
        DC.W    VLIST-8
PBUF:   DC.W    DOCOL,BBUF,LIT,4,PLUS,PLUS,DUP,LIMIT,EQUAL,ZBRAN,PBUF1-*,DROP,FIRST
PBUF1:  DC.W    DUP,PREV,AT,SUBB,SEMIS

        DC.B    0,$86           * UPDATE
        DC.B    'UPDAT'
        DC.B    $80+'E'
        DC.W    PBUF-7
UPDAT:  DC.W    DOCOL,PREV,AT,AT,LIT,$8000,ORR,PREV,AT,LSTORE,SEMIS

        DC.B    $8D             * EMPTY-BUFFERS
        DC.B    'EMPTY-BUFFER'
        DC.B    $80+'S'
        DC.W    UPDAT-$09
MTBUF:  DC.W    DOCOL,FIRST,LIMIT,OVER,SUBB,ERASEE,SEMIS

        DC.B    0,$86           * BUFFER
        DC.B    'BUFFE'
        DC.B    $80+'R'
        DC.W    MTBUF-$10
BUFFE:  DC.W    DOCOL,USE,AT,DUP,TOR
BUFF1:  DC.W    PBUF,ZBRAN,BUFF1-*,USE,LSTORE,RR,AT,ZLESS,ZBRAN,BUFF2-*
        DC.W    RR,TWOP,RR,AT,LIT,$7FFF,ANDD,ZERO,RSLW
BUFF2:  DC.W    RR,LSTORE,RR,PREV,LSTORE,FROMR,TWOP,SEMIS

        DC.B    $85             * BLOCK
        DC.B    'BLOC'
        DC.B    $80+'K'
        DC.W    BUFFE-$09
BLOCK:  DC.W    DOCOL,OFSET,AT,PLUS,TOR,PREV,AT,DUP,AT,RR,SUBB,DUP,PLUS,ZBRAN,BLOC1-*
BLOC2:  DC.W    PBUF,ZEQU,ZBRAN,BLOC3-*,DROP,RR,BUFFE,DUP,RR,ONE,RSLW,TWO,SUBB
BLOC3:  DC.W    DUP,AT,RR,SUBB,DUP,PLUS,ZEQU,ZBRAN,BLOC2-*,DUP,PREV,LSTORE
BLOC1:  DC.W    FROMR,DROP,TWOP,SEMIS

        DC.B    0,$86           * (LINE)
        DC.B    '(LINE'
        DC.B    $80+')'
        DC.W    BLOCK-8
PLINE:  DC.W    DOCOL,TOR,CSLL,BBUF,SSMOD,FROMR,BSCR,STAR,PLUS,BLOCK,PLUS,CSLL,SEMIS

        DC.B    $85             * .LINE
        DC.B    '.LIN'
        DC.B    $80+'E'
        DC.W    PLINE-$09
DLINE:  DC.W    DOCOL,PLINE,DTRAI,TYPE,SEMIS

        DC.B    $87             * MESSAGE
        DC.B    'MESSAG'
        DC.B    $80+'E'
        DC.W    DLINE-8
MESS:   DC.W    DOCOL,WARN,AT,ZBRAN,MESS1-*,DDUP,ZBRAN,MESS2-*,LIT,4,OFSET,AT
        DC.W    BSCR,SLASH,SUBB,DLINE
MESS2:  DC.W    BRAN,MESS3-*
MESS1:  DC.W    PDOTQ
        DC.B    5
        DC.B    'MSG #'
        DC.W    DOT
MESS3:  DC.W    SEMIS

        DC.B    0,$84           * LOAD
        DC.B    'LOA'
        DC.B    $80+'D'
        DC.W    MESS-$0A
LLOAD:  DC.W    DOCOL,LBLK,AT,TOR,INN,AT,TOR,ZERO,INN,LSTORE,BSCR,STAR,LBLK,LSTORE
        DC.W    INTER,FROMR,INN,LSTORE,FROMR,LBLK,LSTORE,SEMIS

        DC.B    $C3             * -->
        DC.B    '--'
        DC.B    $80+'>'
        DC.W    LLOAD-7
ARROW:  DC.W    DOCOL,QLOAD,ZERO,INN,LSTORE,BSCR,LBLK,AT,OVER,MODD,SUBB,LBLK,PSTOR,SEMIS

        DC.B    0,$84           * LIST
        DC.B    'LIS'
        DC.B    $80+'T'
        DC.W    ARROW-6
LLIST:  DC.W    DOCOL,DEC,CR,DUP,SCR,LSTORE,PDOTQ
        DC.B    5
        DC.B    'SCR #'
        DC.W    DOT,LIT,$10,ZERO,XDO
LIST1:  DC.W    CR,RR,THREE,DOTR,SPACE,RR,SCR,AT,DLINE,XLOOP,LIST1-*,CR,SEMIS

        DC.B    $85             * INDEX
        DC.B    'INDE'
        DC.B    $80+'X'
        DC.W    LLIST-7
INDEX:  DC.W    DOCOL,CR,ONEP,LSWAP,XDO
INDE1:  DC.W    CR,RR,THREE,DOTR,SPACE,ZERO,RR,DLINE,QTERM,ZBRAN,INDE2-*,LEAVE
INDE2:  DC.W    XLOOP,INDE1-*,SEMIS
*---------------------------------------------------
* rosco_m68k EXTENSIONS: FLUSH, EDIT, INCLUDE, BYE
*---------------------------------------------------
NFA_FLUSH:
        DC.B    $85             * FLUSH (1+5 = 6 bytes, even)
        DC.B    'FLUS'
        DC.B    $80+'H'
        DC.W    INDEX-8
FLUSH:  DC.W    DOCOL
        DC.W    LIT,NBUF+1,ZERO,XDO
FLUS1:  DC.W    ZERO,BUFFE,DROP
        DC.W    XLOOP,FLUS1-*
        DC.W    SEMIS

        DC.B    0               * Pad before NFA so NFA_EDIT points to $84 and ends even
NFA_EDIT:
        DC.B    $84             * EDIT (1+4 = 5 bytes -> even after $84)
        DC.B    'EDI'
        DC.B    $80+'T'
        DC.W    NFA_FLUSH
EDIT:   DC.W    DOCOL
        DC.W    FLUSH
        DC.W    XEDIT
        DC.W    MTBUF
        DC.W    SEMIS

NFA_XEDIT:
        DC.B    $85             * (EDX) (1+5 = 6 bytes, even)
        DC.B    '(EDX'
        DC.B    $80+')'
        DC.W    NFA_EDIT
XEDIT:  DC.W    2+*
        MOVEM.L D0-D2/A0-A2,-(A7)
        MOVEQ   #0,D0
        MOVE.W  (A3)+,D0        * scr# from data stack
        MOVE.L  A7,SAVED_A7
        MOVEA.L $00000414,A7
        SUBA.W  #$400,A7
        MOVE.L  D0,-(A7)
        MOVE.L  VEC_SCR_EDIT,A0
        JSR     (A0)
        MOVEA.L SAVED_A7,A7
        MOVEM.L (A7)+,D0-D2/A0-A2
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

NFA_INCL:
        DC.B    $87             * INCLUDE (1+7 = 8 bytes, even)
        DC.B    'INCLUD'
        DC.B    $80+'E'
        DC.W    NFA_XEDIT
INCL:   DC.W    DOCOL
        DC.W    BL,WORD
        DC.W    HERE,XINCL
        DC.W    SEMIS

        DC.B    0               * Pad before NFA so NFA_XINCL points to $86 and ends even
NFA_XINCL:
        DC.B    $86             * (INCL) (1+6 = 7 bytes -> even after $86)
        DC.B    '(INCL'
        DC.B    $80+')'
        DC.W    NFA_INCL
XINCL:  DC.W    2+*
        MOVEM.L D0-D2/A0-A2,-(A7)
        MOVEQ   #0,D0
        MOVE.W  (A3)+,D0        * 16-bit pointer to counted filename string
        MOVE.L  A7,SAVED_A7
        MOVEA.L $00000414,A7
        SUBA.W  #$400,A7
        MOVE.L  D0,-(A7)
        MOVE.L  VEC_INC_OPEN,A0
        JSR     (A0)
        MOVEA.L SAVED_A7,A7
        MOVEM.L (A7)+,D0-D2/A0-A2
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

NFA_BYE:
        DC.B    $83             * BYE (1+3 = 4 bytes, even)
        DC.B    'BY'
        DC.B    $80+'E'
        DC.W    NFA_XINCL
BYE:    DC.W    2+*
        MOVE.L  VEC_BYE,A0
        JSR     (A0)
        RTS

*---------------------------------------------------
* COLD / WARM START & SYSTEM VECTORS
*---------------------------------------------------
        DC.B    0,$84           * COLD
        DC.B    'COL'
        DC.B    $80+'D'
        DC.W    NFA_BYE
COLD:   DC.W    2+*
        MOVE.W  #COLDUS,A0      * BOOTLIST
        MOVE.W  (A0),FORTH+6    * TOP NFA (DR0-6) IN FORTH VOCABULARY
        MOVE.W  4(A0),A6        * SET USER POINTER REG
        MOVE.W  A6,A1           * WORK COPY OF USER PNTR
        MOVE.W  #$0A,D0         * MOVE ELEVEN BOOTUPS
COLD1:  MOVE.W  (A0)+,(A1)+     * ONE AT A TIME
        DBF     D0,COLD1        * UNTIL DONE
        ADD.W   #$1E,A1         * POINT TO BYTE US+34
        MOVE.W  #$0D,D0         * MOVE 14 MORE BOOTUPS
COLD2:  MOVE.W  (A0)+,(A1)+     * ONE AT A TIME
        DBF     D0,COLD2        * UNTIL DONE
        MOVE.W  $36(A6),D0      * GET LIMIT
        MOVE.W  $34(A6),A0      * GET FIRST
        SUB.W   A0,D0           * CALC BUFFER AREA BYTES
        SUBQ.W  #1,D0           * LOOP PREDECREMENT
COLD3:  MOVE.B  #0,(A0)+        * FILL AREA WITH 00
        DBF     D0,COLD3        * UNTIL DONE
        BRA.S   GFRTH
WARM:   DC.W    $3C78,COLDUS+4
GFRTH:  MOVE.W  #ABORT+2,A4     * SET IP REGISTER
        JMP     RPSTO+2         * JUMP TO RP! CODE

COLDUS: DC.W    DR0-6
        DC.W    BSIN            * BKSPKEY
        DC.W    USPAG           * USER PAGE
        DC.W    INITS0          * COMPUTATION STACK
        DC.W    INITR0          * RETURN STACK
        DC.W    BUFE            * TIB
        DC.W    $001F           * WIDTH
        DC.W    $0000           * WARNING
        DC.W    INITDP          * COLD FENCE
        DC.W    INITDP          * DP
        DC.W    VCLINK          * VOC-LINK
        DC.W    BUF1            * FIRST
        DC.W    BUFE            * LIMIT
        DC.W    BUF1            * USE
        DC.W    BUF1            * PREV
        DC.W    EM              * DICTLIMIT
        DC.W    BSOUT           * BKSPEMIT
        DC.W    XEMIT           * ADDRESS OF EMIT SUBROUTINE
        DC.W    XKEY            * ADDRESS OF KEY SUBROUTINE
        DC.W    XQTERM          * ADDRESS OF ?TERMINAL SUBROUTINE
        DC.W    XCR             * ADDRESS OF CR SUBROUTINE
        DC.W    XRSLW           * ADDRESS OF R/W SUBROUTINE
        DC.W    KBBUF           * B/BUF (1024)
        DC.W    BSCRN           * B/SCR (1)
        DC.W    $0040           * C/L (64)

        DC.B    $83             * R/W ( FORTH DISK PRIMITIVE )
        DC.B    'R/'
        DC.B    $80+'W'
        DC.W    COLD-7
RSLW:   DC.W    2+*
        MOVE.W  72(A6),A0
        JSR     (A0)
        MOVE.W  (A4)+,A5
        MOVE.W  (A5)+,A0
        JMP     (A0)

        DC.B    0,$86           * ORIGIN
        DC.B    'ORIGI'
        DC.B    $80+'N'
        DC.W    RSLW-6
ORIG:   DC.W    DOCON
        DC.W    COLDUS-$0C

        DC.B    $87             * +ORIGIN
        DC.B    '+ORIGI'
        DC.B    $80+'N'
        DC.W    ORIG-$09
PORIG:  DC.W    DOCOL,ORIG,PLUS,SEMIS

        DC.B    $83             * DR0
        DC.B    'DR'
        DC.B    $80+'0'
        DC.W    PORIG-$0A
DR0:    DC.W    DOCOL,ZERO,OFSET,LSTORE,SEMIS

INITDP: EQU     *               * START OF USER DICTIONARY

        END
