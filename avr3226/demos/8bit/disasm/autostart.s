; da65 V2.19 - Git 77b648461
; Created:    2026-12-11 18:15:29
; Input file: autostart.bin
; Page:       1


        .setcpu "6502"

; ----------------------------------------------------------------------------
LFB2F           := $FB2F
LFCBA           := $FCBA
LFCC9           := $FCC9
LFCEC           := $FCEC
LFCFA           := $FCFA
LFCFD           := $FCFD
LFD67           := $FD67
LFDED           := $FDED
LFE84           := $FE84
LFE89           := $FE89
LFE93           := $FE93
; ----------------------------------------------------------------------------
        lda     #$16                            ; FF00 A9 16                    ..
        jsr     LFCC9                           ; FF02 20 C9 FC                  ..
        sta     $2E                             ; FF05 85 2E                    ..
        jsr     LFCFA                           ; FF07 20 FA FC                  ..
LFF0A:  ldy     #$24                            ; FF0A A0 24                    .$
        jsr     LFCFD                           ; FF0C 20 FD FC                  ..
        bcs     LFF0A                           ; FF0F B0 F9                    ..
        jsr     LFCFD                           ; FF11 20 FD FC                  ..
        ldy     #$3B                            ; FF14 A0 3B                    .;
LFF16:  jsr     LFCEC                           ; FF16 20 EC FC                  ..
        sta     ($3C,x)                         ; FF19 81 3C                    .<
        eor     $2E                             ; FF1B 45 2E                    E.
        sta     $2E                             ; FF1D 85 2E                    ..
        jsr     LFCBA                           ; FF1F 20 BA FC                  ..
        ldy     #$35                            ; FF22 A0 35                    .5
        bcc     LFF16                           ; FF24 90 F0                    ..
        jsr     LFCEC                           ; FF26 20 EC FC                  ..
        cmp     $2E                             ; FF29 C5 2E                    ..
        beq     LFF3A                           ; FF2B F0 0D                    ..
        lda     #$C5                            ; FF2D A9 C5                    ..
        jsr     LFDED                           ; FF2F 20 ED FD                  ..
        lda     #$D2                            ; FF32 A9 D2                    ..
        jsr     LFDED                           ; FF34 20 ED FD                  ..
        jsr     LFDED                           ; FF37 20 ED FD                  ..
LFF3A:  lda     #$87                            ; FF3A A9 87                    ..
        jmp     LFDED                           ; FF3C 4C ED FD                 L..

; ----------------------------------------------------------------------------
        lda     $48                             ; FF3F A5 48                    .H
        pha                                     ; FF41 48                       H
        lda     $45                             ; FF42 A5 45                    .E
        ldx     $46                             ; FF44 A6 46                    .F
        ldy     $47                             ; FF46 A4 47                    .G
        plp                                     ; FF48 28                       (
        rts                                     ; FF49 60                       `

; ----------------------------------------------------------------------------
        sta     $45                             ; FF4A 85 45                    .E
        stx     $46                             ; FF4C 86 46                    .F
        sty     $47                             ; FF4E 84 47                    .G
        php                                     ; FF50 08                       .
        pla                                     ; FF51 68                       h
        sta     $48                             ; FF52 85 48                    .H
        tsx                                     ; FF54 BA                       .
        stx     $49                             ; FF55 86 49                    .I
        cld                                     ; FF57 D8                       .
        rts                                     ; FF58 60                       `

; ----------------------------------------------------------------------------
        jsr     LFE84                           ; FF59 20 84 FE                  ..
        jsr     LFB2F                           ; FF5C 20 2F FB                  /.
        jsr     LFE93                           ; FF5F 20 93 FE                  ..
        jsr     LFE89                           ; FF62 20 89 FE                  ..
LFF65:  cld                                     ; FF65 D8                       .
        jsr     LFF3A                           ; FF66 20 3A FF                  :.
        lda     #$AA                            ; FF69 A9 AA                    ..
        sta     $33                             ; FF6B 85 33                    .3
        jsr     LFD67                           ; FF6D 20 67 FD                  g.
        jsr     LFFC7                           ; FF70 20 C7 FF                  ..
LFF73:  jsr     LFFA7                           ; FF73 20 A7 FF                  ..
        sty     $34                             ; FF76 84 34                    .4
        ldy     #$17                            ; FF78 A0 17                    ..
LFF7A:  dey                                     ; FF7A 88                       .
        bmi     LFF65                           ; FF7B 30 E8                    0.
        cmp     LFFCC,y                         ; FF7D D9 CC FF                 ...
        bne     LFF7A                           ; FF80 D0 F8                    ..
        jsr     LFFBE                           ; FF82 20 BE FF                  ..
        ldy     $34                             ; FF85 A4 34                    .4
        jmp     LFF73                           ; FF87 4C 73 FF                 Ls.

; ----------------------------------------------------------------------------
LFF8A:  ldx     #$03                            ; FF8A A2 03                    ..
        asl     a                               ; FF8C 0A                       .
        asl     a                               ; FF8D 0A                       .
        asl     a                               ; FF8E 0A                       .
        asl     a                               ; FF8F 0A                       .
LFF90:  asl     a                               ; FF90 0A                       .
        rol     $3E                             ; FF91 26 3E                    &>
        rol     $3F                             ; FF93 26 3F                    &?
        dex                                     ; FF95 CA                       .
        bpl     LFF90                           ; FF96 10 F8                    ..
LFF98:  lda     $31                             ; FF98 A5 31                    .1
        bne     LFFA2                           ; FF9A D0 06                    ..
        lda     $3F,x                           ; FF9C B5 3F                    .?
        sta     $3D,x                           ; FF9E 95 3D                    .=
        sta     $41,x                           ; FFA0 95 41                    .A
LFFA2:  inx                                     ; FFA2 E8                       .
        beq     LFF98                           ; FFA3 F0 F3                    ..
        bne     LFFAD                           ; FFA5 D0 06                    ..
LFFA7:  ldx     #$00                            ; FFA7 A2 00                    ..
        stx     $3E                             ; FFA9 86 3E                    .>
        stx     $3F                             ; FFAB 86 3F                    .?
LFFAD:  lda     $0200,y                         ; FFAD B9 00 02                 ...
        iny                                     ; FFB0 C8                       .
        eor     #$B0                            ; FFB1 49 B0                    I.
        cmp     #$0A                            ; FFB3 C9 0A                    ..
        bcc     LFF8A                           ; FFB5 90 D3                    ..
        adc     #$88                            ; FFB7 69 88                    i.
        cmp     #$FA                            ; FFB9 C9 FA                    ..
        bcs     LFF8A                           ; FFBB B0 CD                    ..
        rts                                     ; FFBD 60                       `

; ----------------------------------------------------------------------------
LFFBE:  lda     #$FE                            ; FFBE A9 FE                    ..
        pha                                     ; FFC0 48                       H
        lda     LFFE3,y                         ; FFC1 B9 E3 FF                 ...
        pha                                     ; FFC4 48                       H
        lda     $31                             ; FFC5 A5 31                    .1
LFFC7:  ldy     #$00                            ; FFC7 A0 00                    ..
        sty     $31                             ; FFC9 84 31                    .1
        rts                                     ; FFCB 60                       `

; ----------------------------------------------------------------------------
LFFCC:  ldy     $BEB2,x                         ; FFCC BC B2 BE                 ...
        .byte   $B2                             ; FFCF B2                       .
        .byte   $EF                             ; FFD0 EF                       .
        cpy     $B2                             ; FFD1 C4 B2                    ..
        lda     #$BB                            ; FFD3 A9 BB                    ..
        ldx     $A4                             ; FFD5 A6 A4                    ..
        asl     $95                             ; FFD7 06 95                    ..
        .byte   $07                             ; FFD9 07                       .
        .byte   $02                             ; FFDA 02                       .
        ora     $F0                             ; FFDB 05 F0                    ..
        brk                                     ; FFDD 00                       .
        .byte   $EB                             ; FFDE EB                       .
        .byte   $93                             ; FFDF 93                       .
        .byte   $A7                             ; FFE0 A7                       .
        dec     $99                             ; FFE1 C6 99                    ..
LFFE3:  .byte   $B2                             ; FFE3 B2                       .
        cmp     #$BE                            ; FFE4 C9 BE                    ..
        cmp     ($35,x)                         ; FFE6 C1 35                    .5
        sty     $96C4                           ; FFE8 8C C4 96                 ...
        .byte   $AF                             ; FFEB AF                       .
        .byte   $17                             ; FFEC 17                       .
        .byte   $17                             ; FFED 17                       .
        .byte   $2B                             ; FFEE 2B                       +
        .byte   $1F                             ; FFEF 1F                       .
        .byte   $83                             ; FFF0 83                       .
        .byte   $7F                             ; FFF1 7F                       .
        eor     $B5CC,x                         ; FFF2 5D CC B5                 ]..
        .byte   $FC                             ; FFF5 FC                       .
        .byte   $17                             ; FFF6 17                       .
        .byte   $17                             ; FFF7 17                       .
        sbc     $03,x                           ; FFF8 F5 03                    ..
        .byte   $FB                             ; FFFA FB                       .
        .byte   $03                             ; FFFB 03                       .
        .byte   $62                             ; FFFC 62                       b
        .byte   $FA                             ; FFFD FA                       .
        rti                                     ; FFFE 40                       @

; ----------------------------------------------------------------------------
        .byte   $FA                             ; FFFF FA                       .
