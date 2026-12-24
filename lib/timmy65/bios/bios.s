; ============================================================================
; Timmy65 Wozmon Clone + 65C02 Disassembler & Mini-Assembler (ca65)
; Commands:
;   F800            Examine single byte at $F800
;   F800.F83F       Hex dump range $F800..$F83F (8 bytes/line)
;   0300: A9 42 60  Deposit bytes starting at $0300
;   0300R           Run (JMP) at $0300 (use RTS to return to monitor)
;   0300L           Disassemble 16 instructions at $0300
;   0300!           Assemble 65C02 instructions at $0300 (blank/ESC exits)
;   ESC             Cancel current line ('\')
;
; Places vectors in memory for IRQ ($7FFE) and NMI ($7FFC) to allow software
; to install ISRs.
; ============================================================================
.setcpu "65C02"

; --- Hardware MMIO ($F000-$F7FF) ---
UART_DATA   = $F000
UART_STATUS = $F001         ; bit 7: TX empty, bit 6: TX full, bit 0: RX ready
GPIO_DATA   = $F002         ; 4 banks, $F002-$F005
GPIO_DIR    = $F012         ; 4 banks, $F012-$F015 (1 = output)
INT_ENABLE  = $F022
INT_PENDING = $F023         ; write 1 to clear

; --- Zero-page workspace ---
XAML        = $24           ; Last opened examine address (lo/hi)
XAMH        = $25
STL         = $26           ; Store address (lo/hi)
STH         = $27
L           = $28           ; Hex parser value (lo/hi)
H           = $29
YSAV        = $2A           ; Saved Y index for hex parser
MODE        = $2B           ; $00 = XAM, $01 = STOR, $80 = BLOCK XAM

; --- Input line buffer ---
IN          = $0200         ; 128-byte line buffer

.segment "CODE"             ; Assemble at $F800

stub_rti:
        RTI

reset:
        SEI
        CLD
        LDX #$FF
        TXS

        ; Quiet the hardware (matters after a warm reset)
        STZ INT_ENABLE  ; disable all interrupt sources
        LDX #$03
@gpio:
        STZ GPIO_DIR,X  ; inputs first, so clearing data can't glitch pins
        STZ GPIO_DATA,X
        DEX
        BPL @gpio

        ; Default user IRQ/NMI vectors to a bare RTI
        LDA #<stub_rti
        STA $7FFC       ; store lo byte of PC
        STA $7FFE
        LDA #>stub_rti
        STA $7FFD       ; store hi byte of PC
        STA $7FFF

        LDA #$FF
        STA INT_PENDING ; drop stale pending interrupts
        LDA UART_DATA   ; discard any stale RX byte

        ; Print startup banner
        LDX #$00
@banner:
        LDA banner_msg,X
        BEQ escape
        JSR uart_putc
        INX
        BRA @banner

; --- Cancel line & start fresh ---
escape:
        LDA #'\'
        JSR uart_putc

getline:
        CLD                 ; user code may return with decimal mode set
        JSR print_crlf
        JSR read_line
        BCS escape

; --- Parse input line ---
parse_line:
        LDY #$FF
        STZ MODE            ; Default to XAM mode

nextitem:
        INY
        LDA IN,Y
        CMP #$0D            ; End of line?
        BEQ getline
        CMP #' '            ; Skip whitespace
        BEQ nextitem
        CMP #'.'            ; Block examine mode
        BEQ @set_block
        CMP #':'            ; Store mode
        BEQ @set_stor
        CMP #'R'            ; Run at XAM
        BEQ @run_cmd
        CMP #'L'            ; Disassemble 16 instructions at XAM
        BEQ @disasm_cmd
        CMP #'!'            ; Mini-assembler at XAM
        BEQ @asm_cmd
        BRA parse_hex

@set_block:
        LDA #$80
        STA MODE
        BRA nextitem

@set_stor:
        LDA #$01
        STA MODE
        BRA nextitem

@disasm_cmd:
        JSR disasm_block
        JMP nextitem

@asm_cmd:
        JSR asm_loop
        JMP getline

@run_cmd:
        ; Push return address (getline - 1) so user code can RTS back
        LDA #>(getline - 1)
        PHA
        LDA #<(getline - 1)
        PHA
        JMP (XAML)

; --- Read uppercase line into IN (returns CLC on CR, SEC on ESC/overflow) ---
read_line:
        LDY #$00
@nextchar:
        JSR uart_getc
        CMP #$0D            ; CR
        BEQ @got_cr
        CMP #$0A            ; LF
        BEQ @got_cr
        CMP #$1B            ; ESC
        BEQ @esc
        CMP #$08            ; Backspace
        BEQ @backspace
        CMP #$7F            ; DEL
        BEQ @backspace

        ; Uppercase 'a'..'z'
        CMP #'a'
        BCC @store_ch
        CMP #'z'+1
        BCS @store_ch
        AND #$DF

@store_ch:
        CPY #$7E            ; Buffer full?
        BCS @esc
        STA IN,Y
        JSR uart_putc
        INY
        BRA @nextchar

@backspace:
        CPY #$00
        BEQ @nextchar
        DEY
        LDA #$08
        JSR uart_putc
        LDA #' '
        JSR uart_putc
        LDA #$08
        JSR uart_putc
        BRA @nextchar

@got_cr:
        LDA #$0D
        STA IN,Y
        JSR print_crlf
        CLC
        RTS

@esc:
        SEC
        RTS

; --- Parse 16-bit hex value into H:L ---
parse_hex:
        JSR read_hex
        BCC @has_digits
        JMP escape
@has_digits:
        DEY                 ; Re-read delimiter on nextitem

        BIT MODE
        BMI block_xam       ; Bit 7 set: '.' range dump
        LDA MODE
        BNE do_store        ; Bit 0 set: ':' store byte

; --- Single-byte examine (XAM) ---
        LDA L
        STA STL
        STA XAML
        LDA H
        STA STH
        STA XAMH

        JSR print_addr
        JSR dis_space
        LDA (XAML)
        JSR print_hex
        JMP nextitem

; --- Store byte (STOR) ---
do_store:
        LDA L
        STA (STL)
        INC STL
        BNE @no_carry
        INC STH
@no_carry:
        JMP nextitem

; --- Block examine (XAM+1 .. H:L) ---
block_xam:
        ; Stop when XAM >= H:L (unsigned 16-bit)
        LDA XAMH
        CMP H
        BCC @step           ; XAMH < H
        BNE @done           ; XAMH > H
        LDA XAML
        CMP L
        BCS @done           ; XAML >= L

@step:
        INC XAML
        BNE @no_wrap
        INC XAMH
@no_wrap:
        LDA XAML
        AND #$07            ; New line every 8 bytes
        BNE @same_line
        JSR print_crlf
        JSR print_addr
@same_line:
        JSR dis_space
        LDA (XAML)
        JSR print_hex
        BRA block_xam

@done:
        STZ MODE
        JMP nextitem

; ============================================================================
; I/O & Formatting Routines
; ============================================================================
print_addr:
        LDA XAMH
        JSR print_hex
        LDA XAML
        JSR print_hex
        LDA #':'
        JMP uart_putc

print_crlf:
        LDA #$0D
        JSR uart_putc
        LDA #$0A
        JMP uart_putc

print_hex:
        PHA
        LSR
        LSR
        LSR
        LSR
        JSR @nibble
        PLA
        AND #$0F
@nibble:
        CLC
        ADC #'0'
        CMP #'9'+1
        BCC @emit
        ADC #$06
@emit:
        JMP uart_putc

; Blocking UART TX (bit 6 = TX FIFO full)
uart_putc:
        BIT UART_STATUS
        BVS uart_putc
        STA UART_DATA
        RTS

; Blocking UART RX (bit 0 = RX ready)
uart_getc:
        LDA UART_STATUS
        AND #$01
        BEQ uart_getc
        LDA UART_DATA
        RTS

; Minimal IRQ/NMI stub
irq_handler:
        PHA
        PHX
        PHY
        TSX
        LDA $0104,X         ; stacked P
        AND #$10
        BNE @brk
        PLY
        PLX
        PLA
        JMP ($7FFE)         ; user IRQ vector in RAM[cite: 6]

@brk:
        JSR print_crlf
        LDY #$00
@tag:
        LDA brk_hdr,Y
        BEQ @regs
        JSR uart_putc
        INY
        BRA @tag

@regs:
        ; Stack offsets relative to SP+1 in X:
        ;   +1: Y, +2: X, +3: A, +4: P, +5: PCL, +6: PCH
        LDA $0103,X         ; A
        JSR brk_byte
        LDA $0102,X         ; X
        JSR brk_byte
        LDA $0101,X         ; Y
        JSR brk_byte
        LDA $0104,X         ; P
        JSR brk_byte
        LDA #' '
        JSR uart_putc
        LDA $0106,X         ; PCH
        JSR print_hex
        LDA $0105,X         ; PCL
        JSR print_hex
        JSR print_crlf
        JMP escape          ; Wozmon cancel/prompt[cite: 6]

brk_byte:
        PHA
        LDA #' '
        JSR uart_putc
        PLA
        JMP print_hex

brk_hdr:
        .byte "BRK", $00

nmi_handler:
        JMP ($7FFC)

banner_msg:
        .byte $0D, $0A, "TIMMY65 WOZMON", $0D, $0A, $00

; ============================================================================
; Timmy65 65C02 Disassembler (ca65)
; Usage from Wozmon:
;   F800L       Examine $F800, then disassemble 16 instructions from $F800
;   L           Continue disassembling the next 16 instructions
; ============================================================================

; --- Zero-page scratch (continues after Wozmon's $24..$2B) ---
DIS_CNT = $2C
DIS_OP  = $2D
DIS_MD  = $2E
DIS_LEN = $2F
DIS_B1  = $30
DIS_B2  = $31
DIS_TL  = $32
DIS_TH  = $33

; --- Addressing modes ---
M_IMP = 0       ; 1 byte:  SEI
M_ACC = 1       ; 1 byte:  ASL A
M_IMM = 2       ; 2 bytes: #$xx
M_ZP  = 3       ; 2 bytes: $xx
M_ZPX = 4       ; 2 bytes: $xx,X
M_ZPY = 5       ; 2 bytes: $xx,Y
M_ABS = 6       ; 3 bytes: $xxxx
M_ABX = 7       ; 3 bytes: $xxxx,X
M_ABY = 8       ; 3 bytes: $xxxx,Y
M_IND = 9       ; 3 bytes: ($xxxx)
M_INX = 10      ; 2 bytes: ($xx,X)
M_INY = 11      ; 2 bytes: ($xx),Y
M_ZPI = 12      ; 2 bytes: ($xx)
M_AIX = 13      ; 3 bytes: ($xxxx,X)
M_REL = 14      ; 2 bytes: $xxxx (resolved PC + 2 + rel)

; --- Mnemonic indices (0..64, *3 fits in 8-bit X) ---
MN_BAD =  0     ; ???
MN_ADC =  1
MN_AND =  2
MN_ASL =  3
MN_BCC =  4
MN_BCS =  5
MN_BEQ =  6
MN_BIT =  7
MN_BMI =  8
MN_BNE =  9
MN_BPL = 10
MN_BRA = 11
MN_BRK = 12
MN_BVC = 13
MN_BVS = 14
MN_CLC = 15
MN_CLD = 16
MN_CLI = 17
MN_CLV = 18
MN_CMP = 19
MN_CPX = 20
MN_CPY = 21
MN_DEC = 22
MN_DEX = 23
MN_DEY = 24
MN_EOR = 25
MN_INC = 26
MN_INX = 27
MN_INY = 28
MN_JMP = 29
MN_JSR = 30
MN_LDA = 31
MN_LDX = 32
MN_LDY = 33
MN_LSR = 34
MN_NOP = 35
MN_ORA = 36
MN_PHA = 37
MN_PHP = 38
MN_PHX = 39
MN_PHY = 40
MN_PLA = 41
MN_PLP = 42
MN_PLX = 43
MN_PLY = 44
MN_ROL = 45
MN_ROR = 46
MN_RTI = 47
MN_RTS = 48
MN_SBC = 49
MN_SEC = 50
MN_SED = 51
MN_SEI = 52
MN_STA = 53
MN_STX = 54
MN_STY = 55
MN_STZ = 56
MN_TAX = 57
MN_TAY = 58
MN_TRB = 59
MN_TSB = 60
MN_TSX = 61
MN_TXA = 62
MN_TXS = 63
MN_TYA = 64

; ============================================================================
; Disassemble 16 instructions starting at XAMH:XAML
; ============================================================================
disasm_block:
        PHY
        LDA #16
        STA DIS_CNT
@loop:
        JSR print_crlf
        JSR disasm_one
        DEC DIS_CNT
        BNE @loop
        PLY
        RTS

disasm_one:
        ; Print address "XXXX: "
        JSR print_addr
        JSR dis_space

        ; Fetch opcode and look up mode + length
        LDA (XAML)
        STA DIS_OP
        TAX
        LDA op_mode,X
        STA DIS_MD
        TAX
        LDA mode_len,X
        STA DIS_LEN

        ; Fetch & print 1..3 raw hex bytes, advancing XAM
        LDY #$00
@raw_loop:
        CPY DIS_LEN
        BCS @pad_loop
        LDA (XAML)
        CPY #$01
        BNE @chk_b2
        STA DIS_B1
@chk_b2:
        CPY #$02
        BNE @emit_raw
        STA DIS_B2
@emit_raw:
        JSR print_hex
        JSR dis_space
        INC XAML
        BNE @no_inc
        INC XAMH
@no_inc:
        INY
        BRA @raw_loop

        ; Pad raw-byte column to 3 bytes (9 chars)
@pad_loop:
        CPY #$03
        BCS @print_mnem
        JSR dis_space
        JSR dis_space
        JSR dis_space
        INY
        BRA @pad_loop

        ; Print 3-char mnemonic
@print_mnem:
        JSR dis_space
        LDX DIS_OP
        LDA op_mnem,X
        STA DIS_TL
        ASL
        CLC
        ADC DIS_TL          ; A = idx * 3
        TAX
        LDA mnem_tbl,X
        JSR uart_putc
        LDA mnem_tbl+1,X
        JSR uart_putc
        LDA mnem_tbl+2,X
        JSR uart_putc

        ; Print operand according to addressing mode
        LDX DIS_MD
        BEQ @done           ; M_IMP: nothing else
        JSR dis_space

        CPX #M_ACC
        BNE @chk_rel
        LDA #'A'
        JMP uart_putc

@chk_rel:
        CPX #M_REL
        BNE @fmt_op
        ; M_REL: XAM already points to PC + 2
        CLC
        LDA XAML
        ADC DIS_B1
        STA DIS_B1
        LDA XAMH
        ADC #$00
        BIT DIS_B1
        BPL @rel_pos
        DEC A
@rel_pos:
        STA DIS_B2
        LDA #$20            ; 16-bit hex only
        BRA @fmt_run

@fmt_op:
        LDA mode_fmt-2,X
@fmt_run:
        STA DIS_TL
        BPL @no_hash
        LDA #'#'
        JSR uart_putc
@no_hash:
        BIT DIS_TL
        BVC @no_lp
        LDA #'('
        JSR uart_putc
@no_lp:
        LDA #'$'
        JSR uart_putc
        LDA DIS_TL
        AND #$20
        BEQ @hex8
        LDA DIS_B2
        JSR print_hex
@hex8:
        LDA DIS_B1
        JSR print_hex
        LDA DIS_TL
        AND #$10
        BEQ @no_cx
        LDA #','
        JSR uart_putc
        LDA #'X'
        JSR uart_putc
@no_cx:
        LDA DIS_TL
        AND #$08
        BEQ @no_rp
        LDA #')'
        JSR uart_putc
@no_rp:
        LDA DIS_TL
        AND #$04
        BEQ @done
        LDA #','
        JSR uart_putc
        LDA #'Y'
        JMP uart_putc
@done:
        RTS

dis_space:
        LDA #' '
        JMP uart_putc

; Operand format bitmasks for modes M_IMM (2) .. M_AIX (13)
; bit7='#' bit6='(' bit5=16-bit bit4=',X' bit3=')' bit2=',Y'
mode_fmt:
        .byte $80, $00, $10, $04, $20, $30, $24, $68, $58, $4C, $48, $78

; ============================================================================
; Timmy65 Non-Symbolic 65C02 Mini-Assembler
; Shares mnem_tbl / op_mnem / op_mode / mode_len with the disassembler.
; ============================================================================
ASM_MNEM = $34
ASM_MD   = $35
ASM_OP   = $36
ASM_TL   = $37
ASM_TH   = $38

asm_loop:
        JSR print_addr
        LDA #'!'
        JSR uart_putc
        JSR dis_space
        JSR read_line
        BCS @exit

        ; Skip leading spaces; blank line exits
        LDY #$00
@skip_lead:
        LDA IN,Y
        CMP #' '
        BNE @chk_empty
        INY
        BRA @skip_lead
@chk_empty:
        CMP #$0D
        BNE @parse_mnem
@exit:
        RTS

        ; Match 3-char mnemonic in mnem_tbl (indices 1..64)
@parse_mnem:
        LDA #$01
        STA ASM_MNEM
        LDX #$03
@mnem_scan:
        LDA mnem_tbl,X
        CMP IN,Y
        BNE @mnem_next
        LDA mnem_tbl+1,X
        CMP IN+1,Y
        BNE @mnem_next
        LDA mnem_tbl+2,X
        CMP IN+2,Y
        BEQ @mnem_ok
@mnem_next:
        INX
        INX
        INX
        INC ASM_MNEM
        LDA ASM_MNEM
        CMP #65
        BCC @mnem_scan
        JMP asm_err

@mnem_ok:
        INY
        INY
        INY
        LDA IN,Y
        CMP #$0D
        BEQ @mode_imp
        CMP #' '
        BNE @err_jmp

        ; Skip spaces before operand
@skip_op:
        INY
        LDA IN,Y
        CMP #' '
        BEQ @skip_op
        CMP #$0D
        BEQ @mode_imp

        ; Explicit accumulator: "A" followed by EOL/space
        CMP #'A'
        BNE @chk_imm
        LDA IN+1,Y
        CMP #$0D
        BEQ @mode_acc
        CMP #' '
        BEQ @mode_acc
        LDA #'A'            ; Could be hex address like A000
@chk_imm:
        CMP #'#'
        BEQ @parse_imm
        CMP #'('
        BEQ @parse_ind
        BRA @parse_dir

@mode_imp:
        LDA #M_IMP
        STA ASM_MD
        JMP @resolve

@mode_acc:
        LDA #M_ACC
        STA ASM_MD
        JMP @resolve

@err_jmp:
        JMP asm_err

        ; Immediate: #$xx or #xx
@parse_imm:
        INY
        JSR asm_hex_opt
        BCS @err_jmp
        LDA H
        BNE @err_jmp
        LDA #M_IMM
        STA ASM_MD
        JMP @chk_eol

        ; Indirect: ($xx), ($xxxx), ($xx,X), ($xxxx,X), ($xx),Y
@parse_ind:
        INY
        JSR asm_hex_opt
        BCS @err_jmp
        LDA IN,Y
        CMP #','
        BEQ @ind_x
        CMP #')'
        BNE @err_jmp
        INY
        LDA IN,Y
        CMP #','
        BEQ @ind_y
        LDA #M_ZPI
        LDX H
        BEQ @set_md_eol
        LDA #M_IND
        BRA @set_md_eol

@ind_x:
        INY
        LDA IN,Y
        CMP #'X'
        BNE @err_jmp
        INY
        LDA IN,Y
        CMP #')'
        BNE @err_jmp
        INY
        LDA #M_INX
        LDX H
        BEQ @set_md_eol
        LDA #M_AIX
        BRA @set_md_eol

@ind_y:
        INY
        LDA IN,Y
        CMP #'Y'
        BNE @err_jmp
        INY
        LDA H
        BNE @err_jmp
        LDA #M_INY
        BRA @set_md_eol

        ; Direct / indexed: $xx, $xxxx, $xx,X, $xxxx,X, $xx,Y, $xxxx,Y
@parse_dir:
        JSR asm_hex_opt
        BCS @err_jmp
        LDA IN,Y
        CMP #','
        BEQ @dir_idx
        LDA #M_ZP
        LDX H
        BEQ @set_md_eol
        LDA #M_ABS
        BRA @set_md_eol

@dir_idx:
        INY
        LDA IN,Y
        INY
        CMP #'X'
        BEQ @dir_x
        CMP #'Y'
        BEQ @dir_y
        JMP asm_err
@dir_y:
        LDA #M_ZPY
        LDX H
        BEQ @set_md_eol
        LDA #M_ABY
        BRA @set_md_eol

@dir_x:
        LDA #M_ZPX
        LDX H
        BEQ @set_md_eol
        LDA #M_ABX

@set_md_eol:
        STA ASM_MD
@chk_eol:
        LDA IN,Y
        CMP #$0D
        BEQ @resolve
        CMP #' '
        BEQ @resolve
        JMP asm_err

        ; Look up opcode; try promoted mode, then M_REL for branches
@resolve:
        JSR asm_find_op
        BCC @emit
        LDX ASM_MD
        LDA asm_promo_tbl,X
        BMI @try_rel
        STA ASM_MD
        JSR asm_find_op
        BCC @emit

@try_rel:
        LDA ASM_MD
        CMP #M_ABS
        BNE asm_err
        LDA #M_REL
        STA ASM_MD
        JSR asm_find_op
        BCS asm_err

        ; Relative offset = target (H:L) - (XAM + 2)
        CLC
        LDA XAML
        ADC #$02
        STA ASM_TL
        LDA XAMH
        ADC #$00
        STA ASM_TH
        SEC
        LDA L
        SBC ASM_TL
        STA L
        LDA H
        SBC ASM_TH
        BIT L
        BMI @rel_neg
        CMP #$00
        BNE asm_err
        BRA @emit
@rel_neg:
        CMP #$FF
        BNE asm_err

        ; Emit 1..3 bytes at (XAML) and advance XAM
@emit:
        LDX ASM_MD
        LDY mode_len,X
        LDA ASM_OP
        JSR asm_store
        DEY
        BEQ @next
        LDA L
        JSR asm_store
        DEY
        BEQ @next
        LDA H
        JSR asm_store
@next:
        JMP asm_loop

asm_err:
        LDA #'?'
        JSR uart_putc
        JSR print_crlf
        JMP asm_loop

asm_store:
        STA (XAML)
        INC XAML
        BNE @done
        INC XAMH
@done:
        RTS

; Scan op_mnem/op_mode for (ASM_MNEM, ASM_MD). CLC + ASM_OP if found.
asm_find_op:
        LDX #$00
@scan:
        LDA op_mnem,X
        CMP ASM_MNEM
        BNE @next
        LDA op_mode,X
        CMP ASM_MD
        BEQ @found
@next:
        INX
        BNE @scan
        SEC
        RTS
@found:
        STX ASM_OP
        CLC
        RTS

; Parse hex with optional leading '$' into H:L. CLC if >=1 digit, SEC if none.
asm_hex_opt:
        LDA IN,Y
        CMP #'$'
        BNE read_hex
        INY
read_hex:
        STZ L
        STZ H
        STY YSAV
@loop:
        LDA IN,Y
        SEC
        SBC #'0'
        BCC @done
        CMP #10
        BCC @digit
        SBC #$07
        CMP #10
        BCC @done
        CMP #16
        BCS @done
@digit:
        ASL
        ASL
        ASL
        ASL
        LDX #$04
@shift:
        ASL
        ROL L
        ROL H
        DEX
        BNE @shift
        INY
        BRA @loop
@done:
        CPY YSAV
        BEQ @none
        CLC
        RTS
@none:
        SEC
        RTS

; Mode promotion table (ZP->ABS, IMP->ACC, etc.; $FF = no promotion)
asm_promo_tbl:
        .byte M_ACC, $FF, $FF, M_ABS, M_ABX, M_ABY, $FF, $FF
        .byte $FF,   $FF, M_AIX, $FF, M_IND, $FF,   $FF

; ============================================================================
; Lookup Tables
; ============================================================================
mode_len:
        .byte 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 2, 2, 2, 3, 2

mnem_tbl:
        .byte "???","ADC","AND","ASL","BCC","BCS","BEQ","BIT"
        .byte "BMI","BNE","BPL","BRA","BRK","BVC","BVS","CLC"
        .byte "CLD","CLI","CLV","CMP","CPX","CPY","DEC","DEX"
        .byte "DEY","EOR","INC","INX","INY","JMP","JSR","LDA"
        .byte "LDX","LDY","LSR","NOP","ORA","PHA","PHP","PHX"
        .byte "PHY","PLA","PLP","PLX","PLY","ROL","ROR","RTI"
        .byte "RTS","SBC","SEC","SED","SEI","STA","STX","STY"
        .byte "STZ","TAX","TAY","TRB","TSB","TSX","TXA","TXS"
        .byte "TYA"

; 256-byte mnemonic index table ($00..$FF)
op_mnem:
        ; $00-$0F
        .byte MN_BRK, MN_ORA, MN_BAD, MN_BAD, MN_TSB, MN_ORA, MN_ASL, MN_BAD
        .byte MN_PHP, MN_ORA, MN_ASL, MN_BAD, MN_TSB, MN_ORA, MN_ASL, MN_BAD
        ; $10-$1F
        .byte MN_BPL, MN_ORA, MN_ORA, MN_BAD, MN_TRB, MN_ORA, MN_ASL, MN_BAD
        .byte MN_CLC, MN_ORA, MN_INC, MN_BAD, MN_TRB, MN_ORA, MN_ASL, MN_BAD
        ; $20-$2F
        .byte MN_JSR, MN_AND, MN_BAD, MN_BAD, MN_BIT, MN_AND, MN_ROL, MN_BAD
        .byte MN_PLP, MN_AND, MN_ROL, MN_BAD, MN_BIT, MN_AND, MN_ROL, MN_BAD
        ; $30-$3F
        .byte MN_BMI, MN_AND, MN_AND, MN_BAD, MN_BIT, MN_AND, MN_ROL, MN_BAD
        .byte MN_SEC, MN_AND, MN_DEC, MN_BAD, MN_BIT, MN_AND, MN_ROL, MN_BAD
        ; $40-$4F
        .byte MN_RTI, MN_EOR, MN_BAD, MN_BAD, MN_BAD, MN_EOR, MN_LSR, MN_BAD
        .byte MN_PHA, MN_EOR, MN_LSR, MN_BAD, MN_JMP, MN_EOR, MN_LSR, MN_BAD
        ; $50-$5F
        .byte MN_BVC, MN_EOR, MN_EOR, MN_BAD, MN_BAD, MN_EOR, MN_LSR, MN_BAD
        .byte MN_CLI, MN_EOR, MN_PHY, MN_BAD, MN_BAD, MN_EOR, MN_LSR, MN_BAD
        ; $60-$6F
        .byte MN_RTS, MN_ADC, MN_BAD, MN_BAD, MN_STZ, MN_ADC, MN_ROR, MN_BAD
        .byte MN_PLA, MN_ADC, MN_ROR, MN_BAD, MN_JMP, MN_ADC, MN_ROR, MN_BAD
        ; $70-$7F
        .byte MN_BVS, MN_ADC, MN_ADC, MN_BAD, MN_STZ, MN_ADC, MN_ROR, MN_BAD
        .byte MN_SEI, MN_ADC, MN_PLY, MN_BAD, MN_JMP, MN_ADC, MN_ROR, MN_BAD
        ; $80-$8F
        .byte MN_BRA, MN_STA, MN_BAD, MN_BAD, MN_STY, MN_STA, MN_STX, MN_BAD
        .byte MN_DEY, MN_BIT, MN_TXA, MN_BAD, MN_STY, MN_STA, MN_STX, MN_BAD
        ; $90-$9F
        .byte MN_BCC, MN_STA, MN_STA, MN_BAD, MN_STY, MN_STA, MN_STX, MN_BAD
        .byte MN_TYA, MN_STA, MN_TXS, MN_BAD, MN_STZ, MN_STA, MN_STZ, MN_BAD
        ; $A0-$AF
        .byte MN_LDY, MN_LDA, MN_LDX, MN_BAD, MN_LDY, MN_LDA, MN_LDX, MN_BAD
        .byte MN_TAY, MN_LDA, MN_TAX, MN_BAD, MN_LDY, MN_LDA, MN_LDX, MN_BAD
        ; $B0-$BF
        .byte MN_BCS, MN_LDA, MN_LDA, MN_BAD, MN_LDY, MN_LDA, MN_LDX, MN_BAD
        .byte MN_CLV, MN_LDA, MN_TSX, MN_BAD, MN_LDY, MN_LDA, MN_LDX, MN_BAD
        ; $C0-$CF
        .byte MN_CPY, MN_CMP, MN_BAD, MN_BAD, MN_CPY, MN_CMP, MN_DEC, MN_BAD
        .byte MN_INY, MN_CMP, MN_DEX, MN_BAD, MN_CPY, MN_CMP, MN_DEC, MN_BAD
        ; $D0-$DF
        .byte MN_BNE, MN_CMP, MN_CMP, MN_BAD, MN_BAD, MN_CMP, MN_DEC, MN_BAD
        .byte MN_CLD, MN_CMP, MN_PHX, MN_BAD, MN_BAD, MN_CMP, MN_DEC, MN_BAD
        ; $E0-$EF
        .byte MN_CPX, MN_SBC, MN_BAD, MN_BAD, MN_CPX, MN_SBC, MN_INC, MN_BAD
        .byte MN_INX, MN_SBC, MN_NOP, MN_BAD, MN_CPX, MN_SBC, MN_INC, MN_BAD
        ; $F0-$FF
        .byte MN_BEQ, MN_SBC, MN_SBC, MN_BAD, MN_BAD, MN_SBC, MN_INC, MN_BAD
        .byte MN_SED, MN_SBC, MN_PLX, MN_BAD, MN_BAD, MN_SBC, MN_INC, MN_BAD

; 256-byte addressing mode table ($00..$FF)
op_mode:
        ; $00-$0F
        .byte M_IMP, M_INX, M_IMP, M_IMP, M_ZP,  M_ZP,  M_ZP,  M_IMP
        .byte M_IMP, M_IMM, M_ACC, M_IMP, M_ABS, M_ABS, M_ABS, M_IMP
        ; $10-$1F
        .byte M_REL, M_INY, M_ZPI, M_IMP, M_ZP,  M_ZPX, M_ZPX, M_IMP
        .byte M_IMP, M_ABY, M_ACC, M_IMP, M_ABS, M_ABX, M_ABX, M_IMP
        ; $20-$2F
        .byte M_ABS, M_INX, M_IMP, M_IMP, M_ZP,  M_ZP,  M_ZP,  M_IMP
        .byte M_IMP, M_IMM, M_ACC, M_IMP, M_ABS, M_ABS, M_ABS, M_IMP
        ; $30-$3F
        .byte M_REL, M_INY, M_ZPI, M_IMP, M_ZPX, M_ZPX, M_ZPX, M_IMP
        .byte M_IMP, M_ABY, M_ACC, M_IMP, M_ABX, M_ABX, M_ABX, M_IMP
        ; $40-$4F
        .byte M_IMP, M_INX, M_IMP, M_IMP, M_IMP, M_ZP,  M_ZP,  M_IMP
        .byte M_IMP, M_IMM, M_ACC, M_IMP, M_ABS, M_ABS, M_ABS, M_IMP
        ; $50-$5F
        .byte M_REL, M_INY, M_ZPI, M_IMP, M_IMP, M_ZPX, M_ZPX, M_IMP
        .byte M_IMP, M_ABY, M_IMP, M_IMP, M_IMP, M_ABX, M_ABX, M_IMP
        ; $60-$6F
        .byte M_IMP, M_INX, M_IMP, M_IMP, M_ZP,  M_ZP,  M_ZP,  M_IMP
        .byte M_IMP, M_IMM, M_ACC, M_IMP, M_IND, M_ABS, M_ABS, M_IMP
        ; $70-$7F
        .byte M_REL, M_INY, M_ZPI, M_IMP, M_ZPX, M_ZPX, M_ZPX, M_IMP
        .byte M_IMP, M_ABY, M_IMP, M_IMP, M_AIX, M_ABX, M_ABX, M_IMP
        ; $80-$8F
        .byte M_REL, M_INX, M_IMP, M_IMP, M_ZP,  M_ZP,  M_ZP,  M_IMP
        .byte M_IMP, M_IMM, M_IMP, M_IMP, M_ABS, M_ABS, M_ABS, M_IMP
        ; $90-$9F
        .byte M_REL, M_INY, M_ZPI, M_IMP, M_ZPX, M_ZPX, M_ZPY, M_IMP
        .byte M_IMP, M_ABY, M_IMP, M_IMP, M_ABS, M_ABX, M_ABX, M_IMP
        ; $A0-$AF
        .byte M_IMM, M_INX, M_IMM, M_IMP, M_ZP,  M_ZP,  M_ZP,  M_IMP
        .byte M_IMP, M_IMM, M_IMP, M_IMP, M_ABS, M_ABS, M_ABS, M_IMP
        ; $B0-$BF
        .byte M_REL, M_INY, M_ZPI, M_IMP, M_ZPX, M_ZPX, M_ZPY, M_IMP
        .byte M_IMP, M_ABY, M_IMP, M_IMP, M_ABX, M_ABX, M_ABY, M_IMP
        ; $C0-$CF
        .byte M_IMM, M_INX, M_IMP, M_IMP, M_ZP,  M_ZP,  M_ZP,  M_IMP
        .byte M_IMP, M_IMM, M_IMP, M_IMP, M_ABS, M_ABS, M_ABS, M_IMP
        ; $D0-$DF
        .byte M_REL, M_INY, M_ZPI, M_IMP, M_IMP, M_ZPX, M_ZPX, M_IMP
        .byte M_IMP, M_ABY, M_IMP, M_IMP, M_IMP, M_ABX, M_ABX, M_IMP
        ; $E0-$EF
        .byte M_IMM, M_INX, M_IMP, M_IMP, M_ZP,  M_ZP,  M_ZP,  M_IMP
        .byte M_IMP, M_IMM, M_IMP, M_IMP, M_ABS, M_ABS, M_ABS, M_IMP
        ; $F0-$FF
        .byte M_REL, M_INY, M_ZPI, M_IMP, M_IMP, M_ZPX, M_ZPX, M_IMP
        .byte M_IMP, M_ABY, M_IMP, M_IMP, M_IMP, M_ABX, M_ABX, M_IMP

; ============================================================================
; 65C02 Hardware Vectors ($FFFA-$FFFF)
; ============================================================================
.segment "VECTORS"
        .word nmi_handler   ; $FFFA NMI
        .word reset         ; $FFFC RESET
        .word irq_handler   ; $FFFE IRQ/BRK