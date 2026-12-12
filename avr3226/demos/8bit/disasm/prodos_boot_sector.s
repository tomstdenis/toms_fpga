; ProDOS 2.4.2 boot sector (using this to figure out boot errors)

        .setcpu "6502"

; ----------------------------------------------------------------------------
L0912           := $0912
L2000           := $2000
LA132           := $A132
; ----------------------------------------------------------------------------
        sec                                     ; 0801 38                       8
        bcs     L0807                           ; 0802 B0 03                    ..
        jmp     LA132                           ; 0804 4C 32 A1                 L2.

; ----------------------------------------------------------------------------
L0807:  stx     $43     ; X = slot number e.g. $60 for #6
        cmp     #$03    ; are we loaded yet?
        php             ; push SR to stack
        txa             ; A = X (slot number)
        and     #$70    ; A = mask the slot number from bits [6:4]
        lsr     a
        lsr     a
        lsr     a
        lsr     a       ; shift slot number to bits [2:0]
        ora     #$C0    ; OR in $C0 e.g. $C6 for #6
        sta     $49     ; store top byte at $49
        ldy     #$FF
        sty     $48     ; store #$FF at $48 so ($48) points to $CxFF
        plp             ; pull SR from stack
        iny             ; Y = $FF + 1 == 0
        lda     ($48),y ; A = ($CxFF)
        bne     L085B   ; jump if ($CxFF) is non-zero
        bcs     L0831   ; jump to $831 if ($800) is >= #$03
        lda     #$03    ; A = 3
        sta     $0800   ; ($800) = A (3)
        inc     $3D     ; ($3D) += 1
        lda     $49     ; A = #$Cx
        pha             ; push a
        lda     #$5B    ; A = #$5B
        pha             ; push A
        rts             ; effectively "jsr" to $Cx5B + 1 = $Cx5C (rts adds 1 to PC)

; ----------------------------------------------------------------------------
L0831:  sta     $40                             ; 0831 85 40                    .@
        sta     $48                             ; 0833 85 48                    .H
        ldy     #$63                            ; 0835 A0 63                    .c
L0837:  lda     ($48),y                         ; 0837 B1 48                    .H
        sta     $0994,y                         ; 0839 99 94 09                 ...
        iny                                     ; 083C C8                       .
        cpy     #$EB                            ; 083D C0 EB                    ..
        bne     L0837                           ; 083F D0 F6                    ..
        ldx     #$06                            ; 0841 A2 06                    ..
L0843:  ldy     $091D,x                         ; 0843 BC 1D 09                 ...
        lda     $0924,x                         ; 0846 BD 24 09                 .$.
        sta     $09F2,y                         ; 0849 99 F2 09                 ...
        lda     $092B,x                         ; 084C BD 2B 09                 .+.
        sta     $0A7F,x                         ; 084F 9D 7F 0A                 ...
        dex                                     ; 0852 CA                       .
        bpl     L0843                           ; 0853 10 EE                    ..
        lda     #$09                            ; 0855 A9 09                    ..
        sta     $49                             ; 0857 85 49                    .I
        lda     #$86                            ; 0859 A9 86                    ..
L085B:  ldy     #$00                            ; 085B A0 00                    ..
        cmp     #$F9                            ; 085D C9 F9                    ..
        bcs     L0890                           ; 085F B0 2F                    ./
        sta     $48                             ; 0861 85 48                    .H
        sty     $60                             ; 0863 84 60                    .`
        sty     $4A                             ; 0865 84 4A                    .J
        sty     $4C                             ; 0867 84 4C                    .L
        sty     $4E                             ; 0869 84 4E                    .N
        sty     $47                             ; 086B 84 47                    .G
        iny                                     ; 086D C8                       .
        sty     $42                             ; 086E 84 42                    .B
        iny                                     ; 0870 C8                       .
        sty     $46                             ; 0871 84 46                    .F
        lda     #$0C                            ; 0873 A9 0C                    ..
        sta     $61                             ; 0875 85 61                    .a
        sta     $4B                             ; 0877 85 4B                    .K
L0879:  jsr     L0912                           ; 0879 20 12 09                  ..
        bcs     L08E6                           ; 087C B0 68                    .h
        inc     $61                             ; 087E E6 61                    .a
        inc     $61                             ; 0880 E6 61                    .a
        inc     $46                             ; 0882 E6 46                    .F
        lda     $46                             ; 0884 A5 46                    .F
        cmp     #$06                            ; 0886 C9 06                    ..
        bcc     L0879                           ; 0888 90 EF                    ..
        lda     $0C00                           ; 088A AD 00 0C                 ...
        ora     $0C01                           ; 088D 0D 01 0C                 ...
L0890:  bne     L08FF                           ; 0890 D0 6D                    .m
        lda     #$04                            ; 0892 A9 04                    ..
        bne     L0898                           ; 0894 D0 02                    ..
L0896:  lda     $4A                             ; 0896 A5 4A                    .J
L0898:  clc                                     ; 0898 18                       .
        adc     $0C23                           ; 0899 6D 23 0C                 m#.
        tay                                     ; 089C A8                       .
        bcc     L08AC                           ; 089D 90 0D                    ..
        inc     $4B                             ; 089F E6 4B                    .K
        lda     $4B                             ; 08A1 A5 4B                    .K
        lsr     a                               ; 08A3 4A                       J
        bcs     L08AC                           ; 08A4 B0 06                    ..
        cmp     #$0A                            ; 08A6 C9 0A                    ..
        beq     L08FF                           ; 08A8 F0 55                    .U
        ldy     #$04                            ; 08AA A0 04                    ..
L08AC:  sty     $4A                             ; 08AC 84 4A                    .J
        lda     $0902                           ; 08AE AD 02 09                 ...
        and     #$0F                            ; 08B1 29 0F                    ).
        tay                                     ; 08B3 A8                       .
L08B4:  lda     ($4A),y                         ; 08B4 B1 4A                    .J
        cmp     $0902,y                         ; 08B6 D9 02 09                 ...
        bne     L0896                           ; 08B9 D0 DB                    ..
        dey                                     ; 08BB 88                       .
        bpl     L08B4                           ; 08BC 10 F6                    ..
        and     #$F0                            ; 08BE 29 F0                    ).
        cmp     #$20                            ; 08C0 C9 20                    . 
        bne     L08FF                           ; 08C2 D0 3B                    .;
        ldy     #$10                            ; 08C4 A0 10                    ..
        lda     ($4A),y                         ; 08C6 B1 4A                    .J
        cmp     #$FF                            ; 08C8 C9 FF                    ..
        bne     L08FF                           ; 08CA D0 33                    .3
        iny                                     ; 08CC C8                       .
        lda     ($4A),y                         ; 08CD B1 4A                    .J
        sta     $46                             ; 08CF 85 46                    .F
        iny                                     ; 08D1 C8                       .
        lda     ($4A),y                         ; 08D2 B1 4A                    .J
        sta     $47                             ; 08D4 85 47                    .G
        lda     #$00                            ; 08D6 A9 00                    ..
        sta     $4A                             ; 08D8 85 4A                    .J
        ldy     #$1E                            ; 08DA A0 1E                    ..
        sty     $4B                             ; 08DC 84 4B                    .K
        sty     $61                             ; 08DE 84 61                    .a
        iny                                     ; 08E0 C8                       .
        sty     $4D                             ; 08E1 84 4D                    .M
L08E3:  jsr     L0912                           ; call stage 2 entry point (this must return C=1?)
L08E6:  bcs     L08FF                           ; 08E6 B0 17                    ..
        inc     $61                             ; 08E8 E6 61                    .a
        inc     $61                             ; 08EA E6 61                    .a
        ldy     $4E                             ; 08EC A4 4E                    .N
        inc     $4E                             ; 08EE E6 4E                    .N
        lda     ($4A),y                         ; 08F0 B1 4A                    .J
        sta     $46                             ; 08F2 85 46                    .F
        lda     ($4C),y                         ; 08F4 B1 4C                    .L
        sta     $47                             ; 08F6 85 47                    .G
        ora     ($4A),y                         ; 08F8 11 4A                    .J
        bne     L08E3                           ; 08FA D0 E7                    ..
        jmp     L2000                           ; 08FC 4C 00 20                 L. 

; ----------------------------------------------------------------------------

; this is the last byte before the start of the stage 2 boot sector which 
; begins with 0x3F 0x09 which means 0x4C 0x3F 0x09 is "JMP 0x93F"
L08FF:  .byte   $4C                             ; 08FF 4C                       L
