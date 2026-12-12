; da65 V2.19 - Git 77b648461
; Created:    2026-12-11 21:37:40
; Input file: tmp.bin
; Page:       1


        .setcpu "6502"

; ----------------------------------------------------------------------------
L0048           := $0048
L2020           := $2020
LF479           := $F479
LFC58           := $FC58
; ----------------------------------------------------------------------------
        .byte   $3F                             ; 0900 3F                       ?
        ora     #$26                            ; 0901 09 26                    .&
        bvc     L0957                           ; 0903 50 52                    PR
        .byte   $4F                             ; 0905 4F                       O
        .byte   $44                             ; 0906 44                       D
        .byte   $4F                             ; 0907 4F                       O
        .byte   $53                             ; 0908 53                       S
        jsr     L2020                           ; 0909 20 20 20                    
        jsr     L2020                           ; 090C 20 20 20                    
        jsr     L2020                           ; 090F 20 20 20                    

; ENTRY point 
        lda     $60                             ; 0912 A5 60                    .`
        sta     $44                             ; 0914 85 44                    .D
        lda     $61                             ; 0916 A5 61                    .a
        sta     $45                             ; 0918 85 45                    .E
        jmp     (L0048)                         ; 091A 6C 48 00                 lH.

; ----------------------------------------------------------------------------
        php                                     ; 091D 08                       .
        asl     $3F24,x                         ; 091E 1E 24 3F                 .$?
        eor     $47                             ; 0921 45 47                    EG
        ror     $F4,x                           ; 0923 76 F4                    v.
        .byte   $D7                             ; 0925 D7                       .
        cmp     ($B6),y                         ; 0926 D1 B6                    ..
        .byte   $4B                             ; 0928 4B                       K
        ldy     $AC,x                           ; 0929 B4 AC                    ..
        ldx     $2B                             ; 092B A6 2B                    .+
        clc                                     ; 092D 18                       .
        rts                                     ; 092E 60                       `

; ----------------------------------------------------------------------------
        jmp     L09BC                           ; 092F 4C BC 09                 L..

; ----------------------------------------------------------------------------
        lda     #$9F                            ; 0932 A9 9F                    ..
        pha                                     ; 0934 48                       H
        lda     #$FF                            ; 0935 A9 FF                    ..
        pha                                     ; 0937 48                       H
        lda     #$01                            ; 0938 A9 01                    ..
        ldx     #$00                            ; 093A A2 00                    ..
        jmp     LF479                           ; 093C 4C 79 F4                 Ly.

; ----------------------------------------------------------------------------
; ENTRY point from 
        jsr     LFC58                           ; 093F 20 58 FC                  X.
        ldy     #$1C                            ; 0942 A0 1C                    ..
L0944:  lda     L0950,y                         ; 0944 B9 50 09                 .P.
        sta     $05AE,y                         ; 0947 99 AE 05                 ...
        dey                                     ; 094A 88                       .
        bpl     L0944                           ; 094B 10 F7                    ..
L094D:  jmp     L094D                           ; 094D 4C 4D 09                 LM.

; ----------------------------------------------------------------------------
L0950:  tax                                     ; 0950 AA                       .
        tax                                     ; 0951 AA                       .
        tax                                     ; 0952 AA                       .
        ldy     #$D5                            ; 0953 A0 D5                    ..
        .byte   $CE                             ; 0955 CE                       .
        .byte   $C1                             ; 0956 C1                       .
L0957:  .byte   $C2                             ; 0957 C2                       .
        cpy     $A0C5                           ; 0958 CC C5 A0                 ...
        .byte   $D4                             ; 095B D4                       .
        .byte   $CF                             ; 095C CF                       .
        ldy     #$CC                            ; 095D A0 CC                    ..
        .byte   $CF                             ; 095F CF                       .
        cmp     ($C4,x)                         ; 0960 C1 C4                    ..
        ldy     #$D0                            ; 0962 A0 D0                    ..
        .byte   $D2                             ; 0964 D2                       .
        .byte   $CF                             ; 0965 CF                       .
        cpy     $CF                             ; 0966 C4 CF                    ..
        .byte   $D3                             ; 0968 D3                       .
        ldy     #$AA                            ; 0969 A0 AA                    ..
        tax                                     ; 096B AA                       .
        tax                                     ; 096C AA                       .
L096D:  lda     $53                             ; 096D A5 53                    .S
L096F:  and     #$03                            ; 096F 29 03                    ).
        rol     a                               ; 0971 2A                       *
        ora     $2B                             ; 0972 05 2B                    .+
        tax                                     ; 0974 AA                       .
        lda     $C080,x                         ; 0975 BD 80 C0                 ...
        lda     #$2C                            ; 0978 A9 2C                    .,
L097A:  ldx     #$11                            ; 097A A2 11                    ..
L097C:  dex                                     ; 097C CA                       .
        bne     L097C                           ; 097D D0 FD                    ..
        sbc     #$01                            ; 097F E9 01                    ..
        bne     L097A                           ; 0981 D0 F7                    ..
        ldx     $2B                             ; 0983 A6 2B                    .+
        rts                                     ; 0985 60                       `

; ----------------------------------------------------------------------------
        lda     $46                             ; 0986 A5 46                    .F
        and     #$07                            ; 0988 29 07                    ).
        cmp     #$04                            ; 098A C9 04                    ..
        and     #$03                            ; 098C 29 03                    ).
        php                                     ; 098E 08                       .
        asl     a                               ; 098F 0A                       .
        plp                                     ; 0990 28                       (
        rol     a                               ; 0991 2A                       *
        sta     $3D                             ; 0992 85 3D                    .=
        lda     $47                             ; 0994 A5 47                    .G
        lsr     a                               ; 0996 4A                       J
        lda     $46                             ; 0997 A5 46                    .F
        ror     a                               ; 0999 6A                       j
        lsr     a                               ; 099A 4A                       J
        lsr     a                               ; 099B 4A                       J
        sta     $41                             ; 099C 85 41                    .A
        asl     a                               ; 099E 0A                       .
        sta     $51                             ; 099F 85 51                    .Q
        lda     $45                             ; 09A1 A5 45                    .E
        sta     $27                             ; 09A3 85 27                    .'
        ldx     $2B                             ; 09A5 A6 2B                    .+
        lda     $C089,x                         ; 09A7 BD 89 C0                 ...
        jsr     L09BC                           ; 09AA 20 BC 09                  ..
        inc     $27                             ; 09AD E6 27                    .'
        inc     $3D                             ; 09AF E6 3D                    .=
        inc     $3D                             ; 09B1 E6 3D                    .=
        bcs     L09B8                           ; 09B3 B0 03                    ..
        jsr     L09BC                           ; 09B5 20 BC 09                  ..
L09B8:  ldy     $C088,x                         ; 09B8 BC 88 C0                 ...
L09BB:  rts                                     ; 09BB 60                       `

; ----------------------------------------------------------------------------
L09BC:  lda     $40                             ; 09BC A5 40                    .@
        asl     a                               ; 09BE 0A                       .
        sta     $53                             ; 09BF 85 53                    .S
        lda     #$00                            ; 09C1 A9 00                    ..
        sta     $54                             ; 09C3 85 54                    .T
L09C5:  lda     $53                             ; 09C5 A5 53                    .S
        sta     $50                             ; 09C7 85 50                    .P
        sec                                     ; 09C9 38                       8
        sbc     $51                             ; 09CA E5 51                    .Q
        beq     L09E2                           ; 09CC F0 14                    ..
        bcs     L09D4                           ; 09CE B0 04                    ..
        inc     $53                             ; 09D0 E6 53                    .S
        bcc     L09D6                           ; 09D2 90 02                    ..
L09D4:  dec     $53                             ; 09D4 C6 53                    .S
L09D6:  sec                                     ; 09D6 38                       8
        jsr     L096D                           ; 09D7 20 6D 09                  m.
        lda     $50                             ; 09DA A5 50                    .P
        clc                                     ; 09DC 18                       .
        jsr     L096F                           ; 09DD 20 6F 09                  o.
        bne     L09C5                           ; 09E0 D0 E3                    ..
L09E2:  ldy     #$7F                            ; 09E2 A0 7F                    ..
        sty     $52                             ; 09E4 84 52                    .R
        php                                     ; 09E6 08                       .
L09E7:  plp                                     ; 09E7 28                       (
L09E8:  sec                                     ; 09E8 38                       8
        dec     $52                             ; 09E9 C6 52                    .R
        beq     L09BB                           ; 09EB F0 CE                    ..
        clc                                     ; 09ED 18                       .
L09EE:  php                                     ; 09EE 08                       .
L09EF:  dey                                     ; 09EF 88                       .
        beq     L09E7                           ; 09F0 F0 F5                    ..
L09F2:  lda     $C08C,x                         ; 09F2 BD 8C C0                 ...
        bpl     L09F2                           ; 09F5 10 FB                    ..
L09F7:  eor     #$D5                            ; 09F7 49 D5                    I.
        bne     L09EF                           ; 09F9 D0 F4                    ..
L09FB:  lda     $C08C,x                         ; 09FB BD 8C C0                 ...
        bpl     L09FB                           ; 09FE 10 FB                    ..
        cmp     #$AA                            ; 0A00 C9 AA                    ..
        bne     L09F7                           ; 0A02 D0 F3                    ..
        nop                                     ; 0A04 EA                       .
L0A05:  lda     $C08C,x                         ; 0A05 BD 8C C0                 ...
        bpl     L0A05                           ; 0A08 10 FB                    ..
        cmp     #$96                            ; 0A0A C9 96                    ..
        beq     L0A17                           ; 0A0C F0 09                    ..
        plp                                     ; 0A0E 28                       (
        bcc     L09E8                           ; 0A0F 90 D7                    ..
        eor     #$AD                            ; 0A11 49 AD                    I.
        beq     L0A3A                           ; 0A13 F0 25                    .%
L0A15:  bne     L09E8                           ; 0A15 D0 D1                    ..
L0A17:  ldy     #$03                            ; 0A17 A0 03                    ..
L0A19:  sta     $40                             ; 0A19 85 40                    .@
L0A1B:  lda     $C08C,x                         ; 0A1B BD 8C C0                 ...
        bpl     L0A1B                           ; 0A1E 10 FB                    ..
        rol     a                               ; 0A20 2A                       *
        sta     $3C                             ; 0A21 85 3C                    .<
L0A23:  lda     $C08C,x                         ; 0A23 BD 8C C0                 ...
        bpl     L0A23                           ; 0A26 10 FB                    ..
        and     $3C                             ; 0A28 25 3C                    %<
        dey                                     ; 0A2A 88                       .
        bne     L0A19                           ; 0A2B D0 EC                    ..
        plp                                     ; 0A2D 28                       (
        cmp     $3D                             ; 0A2E C5 3D                    .=
        bne     L09E8                           ; 0A30 D0 B6                    ..
        lda     $40                             ; 0A32 A5 40                    .@
        cmp     $41                             ; 0A34 C5 41                    .A
        bne     L0A83                           ; 0A36 D0 4B                    .K
        bcs     L09EE                           ; 0A38 B0 B4                    ..
L0A3A:  ldy     #$56                            ; 0A3A A0 56                    .V
L0A3C:  sty     $3C                             ; 0A3C 84 3C                    .<
L0A3E:  ldy     $C08C,x                         ; 0A3E BC 8C C0                 ...
        bpl     L0A3E                           ; 0A41 10 FB                    ..
        eor     $02D6,y                         ; 0A43 59 D6 02                 Y..
        ldy     $3C                             ; 0A46 A4 3C                    .<
        dey                                     ; 0A48 88                       .
        sta     $0300,y                         ; 0A49 99 00 03                 ...
        bne     L0A3C                           ; 0A4C D0 EE                    ..
L0A4E:  sty     $3C                             ; 0A4E 84 3C                    .<
L0A50:  ldy     $C08C,x                         ; 0A50 BC 8C C0                 ...
        bpl     L0A50                           ; 0A53 10 FB                    ..
        eor     $02D6,y                         ; 0A55 59 D6 02                 Y..
        ldy     $3C                             ; 0A58 A4 3C                    .<
        sta     ($26),y                         ; 0A5A 91 26                    .&
        iny                                     ; 0A5C C8                       .
        bne     L0A4E                           ; 0A5D D0 EF                    ..
L0A5F:  ldy     $C08C,x                         ; 0A5F BC 8C C0                 ...
        bpl     L0A5F                           ; 0A62 10 FB                    ..
        eor     $02D6,y                         ; 0A64 59 D6 02                 Y..
        bne     L0A15                           ; 0A67 D0 AC                    ..
        ldy     #$00                            ; 0A69 A0 00                    ..
L0A6B:  ldx     #$56                            ; 0A6B A2 56                    .V
L0A6D:  dex                                     ; 0A6D CA                       .
        bmi     L0A6B                           ; 0A6E 30 FB                    0.
        lda     ($26),y                         ; 0A70 B1 26                    .&
        lsr     $0300,x                         ; 0A72 5E 00 03                 ^..
        rol     a                               ; 0A75 2A                       *
        lsr     $0300,x                         ; 0A76 5E 00 03                 ^..
        rol     a                               ; 0A79 2A                       *
        sta     ($26),y                         ; 0A7A 91 26                    .&
        iny                                     ; 0A7C C8                       .
        bne     L0A6D                           ; 0A7D D0 EE                    ..
        ldx     $2B                             ; 0A7F A6 2B                    .+
        clc                                     ; 0A81 18                       .
        rts                                     ; 0A82 60                       `

; ----------------------------------------------------------------------------
L0A83:  jmp     L09BC                           ; 0A83 4C BC 09                 L..

; ----------------------------------------------------------------------------
        brk                                     ; 0A86 00                       .
        brk                                     ; 0A87 00                       .
        brk                                     ; 0A88 00                       .
        brk                                     ; 0A89 00                       .
        brk                                     ; 0A8A 00                       .
        brk                                     ; 0A8B 00                       .
        brk                                     ; 0A8C 00                       .
        brk                                     ; 0A8D 00                       .
        brk                                     ; 0A8E 00                       .
        brk                                     ; 0A8F 00                       .
        brk                                     ; 0A90 00                       .
        brk                                     ; 0A91 00                       .
        brk                                     ; 0A92 00                       .
        brk                                     ; 0A93 00                       .
        brk                                     ; 0A94 00                       .
        brk                                     ; 0A95 00                       .
        brk                                     ; 0A96 00                       .
        brk                                     ; 0A97 00                       .
        brk                                     ; 0A98 00                       .
        brk                                     ; 0A99 00                       .
        brk                                     ; 0A9A 00                       .
        brk                                     ; 0A9B 00                       .
        brk                                     ; 0A9C 00                       .
        brk                                     ; 0A9D 00                       .
        brk                                     ; 0A9E 00                       .
        brk                                     ; 0A9F 00                       .
        brk                                     ; 0AA0 00                       .
        brk                                     ; 0AA1 00                       .
        brk                                     ; 0AA2 00                       .
        brk                                     ; 0AA3 00                       .
        brk                                     ; 0AA4 00                       .
        brk                                     ; 0AA5 00                       .
        brk                                     ; 0AA6 00                       .
        brk                                     ; 0AA7 00                       .
        brk                                     ; 0AA8 00                       .
        brk                                     ; 0AA9 00                       .
        brk                                     ; 0AAA 00                       .
        brk                                     ; 0AAB 00                       .
        brk                                     ; 0AAC 00                       .
        brk                                     ; 0AAD 00                       .
        brk                                     ; 0AAE 00                       .
        brk                                     ; 0AAF 00                       .
        brk                                     ; 0AB0 00                       .
        brk                                     ; 0AB1 00                       .
        brk                                     ; 0AB2 00                       .
        brk                                     ; 0AB3 00                       .
        brk                                     ; 0AB4 00                       .
        brk                                     ; 0AB5 00                       .
        brk                                     ; 0AB6 00                       .
        brk                                     ; 0AB7 00                       .
        brk                                     ; 0AB8 00                       .
        brk                                     ; 0AB9 00                       .
        brk                                     ; 0ABA 00                       .
        brk                                     ; 0ABB 00                       .
        brk                                     ; 0ABC 00                       .
        brk                                     ; 0ABD 00                       .
        brk                                     ; 0ABE 00                       .
        brk                                     ; 0ABF 00                       .
        brk                                     ; 0AC0 00                       .
        brk                                     ; 0AC1 00                       .
        brk                                     ; 0AC2 00                       .
        brk                                     ; 0AC3 00                       .
        brk                                     ; 0AC4 00                       .
        brk                                     ; 0AC5 00                       .
        brk                                     ; 0AC6 00                       .
        brk                                     ; 0AC7 00                       .
        brk                                     ; 0AC8 00                       .
        brk                                     ; 0AC9 00                       .
        brk                                     ; 0ACA 00                       .
        brk                                     ; 0ACB 00                       .
        brk                                     ; 0ACC 00                       .
        brk                                     ; 0ACD 00                       .
        brk                                     ; 0ACE 00                       .
        brk                                     ; 0ACF 00                       .
        brk                                     ; 0AD0 00                       .
        brk                                     ; 0AD1 00                       .
        brk                                     ; 0AD2 00                       .
        brk                                     ; 0AD3 00                       .
        brk                                     ; 0AD4 00                       .
        brk                                     ; 0AD5 00                       .
        brk                                     ; 0AD6 00                       .
        brk                                     ; 0AD7 00                       .
        brk                                     ; 0AD8 00                       .
        brk                                     ; 0AD9 00                       .
        brk                                     ; 0ADA 00                       .
        brk                                     ; 0ADB 00                       .
        brk                                     ; 0ADC 00                       .
        brk                                     ; 0ADD 00                       .
        brk                                     ; 0ADE 00                       .
        brk                                     ; 0ADF 00                       .
        brk                                     ; 0AE0 00                       .
        brk                                     ; 0AE1 00                       .
        brk                                     ; 0AE2 00                       .
        brk                                     ; 0AE3 00                       .
        brk                                     ; 0AE4 00                       .
        brk                                     ; 0AE5 00                       .
        brk                                     ; 0AE6 00                       .
        brk                                     ; 0AE7 00                       .
        brk                                     ; 0AE8 00                       .
        brk                                     ; 0AE9 00                       .
        brk                                     ; 0AEA 00                       .
        brk                                     ; 0AEB 00                       .
        brk                                     ; 0AEC 00                       .
        brk                                     ; 0AED 00                       .
        brk                                     ; 0AEE 00                       .
        brk                                     ; 0AEF 00                       .
        brk                                     ; 0AF0 00                       .
        brk                                     ; 0AF1 00                       .
        brk                                     ; 0AF2 00                       .
        brk                                     ; 0AF3 00                       .
        brk                                     ; 0AF4 00                       .
        brk                                     ; 0AF5 00                       .
        brk                                     ; 0AF6 00                       .
        brk                                     ; 0AF7 00                       .
        brk                                     ; 0AF8 00                       .
        brk                                     ; 0AF9 00                       .
        brk                                     ; 0AFA 00                       .
        brk                                     ; 0AFB 00                       .
        brk                                     ; 0AFC 00                       .
        brk                                     ; 0AFD 00                       .
        brk                                     ; 0AFE 00                       .
        brk                                     ; 0AFF 00                       .
