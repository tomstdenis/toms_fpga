; Self-contained Concentric Lo-Res Boxes Boot Sector ($0800)
; Zero-page:
;   $06 = P (phase 0..15)
;   $07 = R (radius 0..19)
;   $08 = X1
;   $09 = X2
;   $0A = Y1
;   $0B = Y2
;   $0C = cur X
;   $0D = cur Y
;   $1E/$1F = ptr into $0400-$07FF
;   $30 = COLOR (0..15)

        .org $0800

        .byte $01           ; 1 sector to load

start:
        LDA $C050           ; Graphics mode
        LDA $C052           ; Full screen (no mixed text)
        LDA $C054           ; Page 1 ($0400-$07FF)

        ; Clear $0400-$07FF to $00 (black even/odd pixels)
        LDA #$00
        STA $1E
        LDA #$04
        STA $1F             ; ptr = $0400
        LDX #$04            ; 4 * 256 = 1024 bytes
        LDY #$00
        TYA
clr_loop:
        STA ($1E),Y
        INY
        BNE clr_loop
        INC $1F
        DEX
        BNE clr_loop

        LDA #$00
        STA $06             ; P = 0

phase_loop:
        LDA #$00
        STA $07             ; R = 0

radius_loop:
        ; color = (R + P) & $0F
        LDA $07
        CLC
        ADC $06
        AND #$0F
        STA $30

        ; X1 = Y1 = 19 - R
        SEC
        LDA #19
        SBC $07
        STA $08
        STA $0A

        ; X2 = Y2 = 20 + R
        CLC
        LDA #20
        ADC $07
        STA $09
        STA $0B

        ; --- Top & Bottom horizontal edges: X = X1..X2, Y = Y1 and Y2 ---
        LDA $08
        STA $0C             ; cur_x = X1
h_edge_loop:
        LDA $0A
        STA $0D
        JSR plot_xy         ; top edge (X1..X2, Y1)

        LDA $0B
        STA $0D
        JSR plot_xy         ; bottom edge (X1..X2, Y2)

        LDA $0C
        CMP $09
        BEQ h_edge_done
        INC $0C
        JMP h_edge_loop
h_edge_done:

        ; --- Left & Right vertical edges: Y = Y1..Y2, X = X1 and X2 ---
        LDA $0A
        STA $0D             ; cur_y = Y1
v_edge_loop:
        LDA $08
        STA $0C
        JSR plot_xy         ; left edge (X1, Y1..Y2)

        LDA $09
        STA $0C
        JSR plot_xy         ; right edge (X2, Y1..Y2)

        LDA $0D
        CMP $0B
        BEQ v_edge_done
        INC $0D
        JMP v_edge_loop
v_edge_done:

        INC $07
        LDA $07
        CMP #20
        BCC radius_loop

        INC $06
        JMP phase_loop

; Plot pixel at ($0C = X [0..39], $0D = Y [0..39]) with color in $30 [0..15]
plot_xy:
        ; row = Y >> 1 (0..19)
        LDA $0D
        LSR A               ; A = row (0..19), C = (Y & 1) -> 0=even (low nibble), 1=odd (high nibble)
        PHP                 ; save odd/even flag in carry on stack

        ; base offset for row A: ((A & 7) << 7) + ((A >> 3) * 40)
        TAX                 ; X = row (0..19)
        AND #$07
        ASL A
        ASL A
        ASL A
        ASL A
        ASL A
        ASL A
        ASL A               ; A = (row & 7) * 128 (low byte in $1E, high carry/bit in $1F)
        STA $1E
        LDA #$00
        ADC #$00            ; carry if (row & 7) >= 2 -> wait: 7*128=896 ($0380), let's compute clean 16-bit:
        STA $1F

        ; Recompute clean 16-bit offset: $0400 + (row & 7)*128 + (row >> 3)*40 + X_pos
        TXA
        AND #$07
        STA $1F
        LDA #$00
        LSR $1F
        ROR A
        STA $1E             ; ($1F:$1E) = (row & 7) * 128

        TXA
        LSR A
        LSR A
        LSR A               ; A = row >> 3 (0, 1, or 2)
        BEQ add_x
        TAY
        LDA $1E
add_40_loop:
        CLC
        ADC #40
        BCC no_inc_hi
        INC $1F
no_inc_hi:
        DEY
        BNE add_40_loop
        STA $1E

add_x:
        LDA $1E
        CLC
        ADC $0C             ; + X (0..39)
        STA $1E
        LDA $1F
        ADC #$04            ; + $0400
        STA $1F

        ; Read-modify-write byte at ($1E),Y with Y=0
        LDY #$00
        LDA ($1E),Y
        PLP                 ; restore carry: 0 = even Y (low nibble), 1 = odd Y (high nibble)
        BCS odd_pixel

even_pixel:
        AND #$F0            ; keep high nibble (odd Y)
        ORA $30             ; set low nibble (even Y)
        STA ($1E),Y
        RTS

odd_pixel:
        AND #$0F            ; keep low nibble (even Y)
        STA $02             ; temp save low nibble
        LDA $30
        ASL A
        ASL A
        ASL A
        ASL A               ; shift color to high nibble
        ORA $02
        STA ($1E),Y
        RTS