; da65 V2.19 - Git 77b648461
; Created:    2026-12-12 07:03:58
; Input file: tmp.bin
; Page:       1


        .setcpu "6502"

; ----------------------------------------------------------------------------
L003E           := $003E
L227D           := $227D
L22EA           := $22EA
L26A8           := $26A8
L26BB           := $26BB
L26D2           := $26D2
L2764           := $2764
L3A84           := $3A84
LFB2F           := $FB2F
LFE89           := $FE89
LFE93           := $FE93
; ----------------------------------------------------------------------------
        lda     $27                             ; 0801 A5 27                    .'
        cmp     #$09                            ; 0803 C9 09                    ..
        bne     L081F                           ; 0805 D0 18                    ..
        lda     $2B                             ; 0807 A5 2B                    .+
        lsr     a                               ; 0809 4A                       J
        lsr     a                               ; 080A 4A                       J
        lsr     a                               ; 080B 4A                       J
        lsr     a                               ; 080C 4A                       J
        ora     #$C0                            ; 080D 09 C0                    ..
        sta     $3F                             ; 080F 85 3F                    .?
        lda     #$5C                            ; 0811 A9 5C                    .\
        sta     L003E                           ; 0813 85 3E                    .>
        clc                                     ; 0815 18                       .
        lda     L08FE                           ; 0816 AD FE 08                 ...
        adc     L08FF                           ; 0819 6D FF 08                 m..
        sta     L08FE                           ; 081C 8D FE 08                 ...
L081F:  ldx     L08FF                           ; 081F AE FF 08                 ...
        bmi     L0839                           ; 0822 30 15                    0.
        lda     L084D,x                         ; 0824 BD 4D 08                 .M.
        sta     $3D                             ; 0827 85 3D                    .=
        dec     L08FF                           ; 0829 CE FF 08                 ...
        lda     L08FE                           ; 082C AD FE 08                 ...
        sta     $27                             ; 082F 85 27                    .'
        dec     L08FE                           ; 0831 CE FE 08                 ...
        ldx     $2B                             ; 0834 A6 2B                    .+
        jmp     (L003E)                         ; 0836 6C 3E 00                 l>.

; ----------------------------------------------------------------------------
L0839:  inc     L08FE                           ; 0839 EE FE 08                 ...
        inc     L08FE                           ; 083C EE FE 08                 ...
        jsr     LFE89                           ; 083F 20 89 FE                  ..
        jsr     LFE93                           ; 0842 20 93 FE                  ..
        jsr     LFB2F                           ; 0845 20 2F FB                  /.
        ldx     $2B                             ; 0848 A6 2B                    .+
        jmp     (L08FD)                         ; 084A 6C FD 08                 l..

; ----------------------------------------------------------------------------
L084D:  brk                                     ; 084D 00                       .
        ora     $090B                           ; 084E 0D 0B 09                 ...
        .byte   $07                             ; 0851 07                       .
        ora     $03                             ; 0852 05 03                    ..
        ora     ($0E,x)                         ; 0854 01 0E                    ..
        .byte   $0C                             ; 0856 0C                       .
        asl     a                               ; 0857 0A                       .
        php                                     ; 0858 08                       .
        asl     $04                             ; 0859 06 04                    ..
        .byte   $02                             ; 085B 02                       .
        .byte   $0F                             ; 085C 0F                       .
        brk                                     ; 085D 00                       .
        jsr     L2764                           ; 085E 20 64 27                  d'
        bcs     L086B                           ; 0861 B0 08                    ..
        lda     #$00                            ; 0863 A9 00                    ..
        tay                                     ; 0865 A8                       .
        sta     $365D                           ; 0866 8D 5D 36                 .]6
        sta     ($40),y                         ; 0869 91 40                    .@
L086B:  lda     $35C5                           ; 086B AD C5 35                 ..5
        jmp     L26D2                           ; 086E 4C D2 26                 L.&

; ----------------------------------------------------------------------------
        lda     $365D                           ; 0871 AD 5D 36                 .]6
        beq     L087E                           ; 0874 F0 08                    ..
        inc     $35BD                           ; 0876 EE BD 35                 ..5
        bne     L087E                           ; 0879 D0 03                    ..
        inc     $35BE                           ; 087B EE BE 35                 ..5
L087E:  lda     #$00                            ; 087E A9 00                    ..
        sta     $365D                           ; 0880 8D 5D 36                 .]6
        jmp     L3A84                           ; 0883 4C 84 3A                 L.:

; ----------------------------------------------------------------------------
        sta     $35BC                           ; 0886 8D BC 35                 ..5
        jsr     L26A8                           ; 0889 20 A8 26                  .&
        jsr     L22EA                           ; 088C 20 EA 22                  ."
        jmp     L227D                           ; 088F 4C 7D 22                 L}"

; ----------------------------------------------------------------------------
        ldy     #$13                            ; 0892 A0 13                    ..
L0894:  lda     ($42),y                         ; 0894 B1 42                    .B
        bne     L08AC                           ; 0896 D0 14                    ..
        iny                                     ; 0898 C8                       .
        cpy     #$17                            ; 0899 C0 17                    ..
        bne     L0894                           ; 089B D0 F7                    ..
        ldy     #$19                            ; 089D A0 19                    ..
L089F:  lda     ($42),y                         ; 089F B1 42                    .B
        sta     $35A4,y                         ; 08A1 99 A4 35                 ..5
        iny                                     ; 08A4 C8                       .
        cpy     #$1D                            ; 08A5 C0 1D                    ..
        bne     L089F                           ; 08A7 D0 F6                    ..
L08A9:  jmp     L26BB                           ; 08A9 4C BB 26                 L.&

; ----------------------------------------------------------------------------
L08AC:  ldx     #$FF                            ; 08AC A2 FF                    ..
        stx     $365D                           ; 08AE 8E 5D 36                 .]6
        bne     L08A9                           ; 08B1 D0 F6                    ..
        brk                                     ; 08B3 00                       .
        brk                                     ; 08B4 00                       .
        brk                                     ; 08B5 00                       .
        brk                                     ; 08B6 00                       .
        brk                                     ; 08B7 00                       .
        brk                                     ; 08B8 00                       .
        brk                                     ; 08B9 00                       .
        brk                                     ; 08BA 00                       .
        brk                                     ; 08BB 00                       .
        brk                                     ; 08BC 00                       .
        brk                                     ; 08BD 00                       .
        brk                                     ; 08BE 00                       .
        brk                                     ; 08BF 00                       .
        brk                                     ; 08C0 00                       .
        brk                                     ; 08C1 00                       .
        brk                                     ; 08C2 00                       .
        brk                                     ; 08C3 00                       .
        brk                                     ; 08C4 00                       .
        brk                                     ; 08C5 00                       .
        brk                                     ; 08C6 00                       .
        brk                                     ; 08C7 00                       .
        brk                                     ; 08C8 00                       .
        brk                                     ; 08C9 00                       .
        brk                                     ; 08CA 00                       .
        brk                                     ; 08CB 00                       .
        brk                                     ; 08CC 00                       .
        brk                                     ; 08CD 00                       .
        brk                                     ; 08CE 00                       .
        brk                                     ; 08CF 00                       .
        brk                                     ; 08D0 00                       .
        brk                                     ; 08D1 00                       .
        brk                                     ; 08D2 00                       .
        brk                                     ; 08D3 00                       .
        brk                                     ; 08D4 00                       .
        brk                                     ; 08D5 00                       .
        brk                                     ; 08D6 00                       .
        brk                                     ; 08D7 00                       .
        brk                                     ; 08D8 00                       .
        brk                                     ; 08D9 00                       .
        brk                                     ; 08DA 00                       .
        brk                                     ; 08DB 00                       .
        brk                                     ; 08DC 00                       .
        brk                                     ; 08DD 00                       .
        brk                                     ; 08DE 00                       .
        brk                                     ; 08DF 00                       .
        brk                                     ; 08E0 00                       .
        brk                                     ; 08E1 00                       .
        brk                                     ; 08E2 00                       .
        brk                                     ; 08E3 00                       .
        brk                                     ; 08E4 00                       .
        brk                                     ; 08E5 00                       .
        brk                                     ; 08E6 00                       .
        brk                                     ; 08E7 00                       .
        brk                                     ; 08E8 00                       .
        brk                                     ; 08E9 00                       .
        brk                                     ; 08EA 00                       .
        brk                                     ; 08EB 00                       .
        brk                                     ; 08EC 00                       .
        brk                                     ; 08ED 00                       .
        brk                                     ; 08EE 00                       .
        brk                                     ; 08EF 00                       .
        brk                                     ; 08F0 00                       .
        brk                                     ; 08F1 00                       .
        brk                                     ; 08F2 00                       .
        brk                                     ; 08F3 00                       .
        brk                                     ; 08F4 00                       .
        brk                                     ; 08F5 00                       .
        brk                                     ; 08F6 00                       .
        brk                                     ; 08F7 00                       .
        brk                                     ; 08F8 00                       .
        brk                                     ; 08F9 00                       .
        brk                                     ; 08FA 00                       .
        brk                                     ; 08FB 00                       .
        brk                                     ; 08FC 00                       .
L08FD:  brk                                     ; 08FD 00                       .
L08FE:  .byte   $37                             ; 08FE 37                       7
L08FF:  .byte   $FF                             ; 08FF FF                       .
