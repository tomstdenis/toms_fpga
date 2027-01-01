#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

enum {
  NONE=0,
// RHS bits
  RHS_ZP_IND,
  RHS_IMM,
  RHS_ZP,
  RHS_ZPX,
  RHS_ZPY,
  RHS_ABS16,
  RHS_ABSX,
  RHS_ABSY,
  RHS_INDX,
  RHS_INDY,
// RETIRE bits 
  RETIRE_ADC,
  RETIRE_AND,
  RETIRE_ASL_RMW,
  RETIRE_BBRBBS,
  RETIRE_BIT,
  RETIRE_BRANCH,
  RETIRE_CMP,
  RETIRE_INCDEC_RMW,
  RETIRE_EOR,
  RETIRE_LOAD,
  RETIRE_LSR,
  RETIRE_OR,
  RETIRE_RMBSMB,
  RETIRE_SBC,
  RETIRE_STACK,
  RETIRE_STORE,
  RETIRE_TRBTSB,
  RETIRE_INDJMP,
  RETIRE_INCDEC,

  TOP_BIT
};

const char *bitnames[] = {
    "NONE", // don't emit this bro
// RHS bits
    "RHS_ZP_IND",
    "RHS_IMM",
    "RHS_ZP",
    "RHS_ZPX",
    "RHS_ZPY",
    "RHS_ABS16",
    "RHS_ABSX",
    "RHS_ABSY",
    "RHS_INDX",
    "RHS_INDY",
// RETIRE bits
    "RETIRE_ADC",
    "RETIRE_AND",
    "RETIRE_ASL_RMW",
    "RETIRE_BBRBBS",
    "RETIRE_BIT",
    "RETIRE_BRANCH",
    "RETIRE_CMP",
    "RETIRE_INCDEC_RMW",
    "RETIRE_EOR",
    "RETIRE_LOAD",
    "RETIRE_LSR",
    "RETIRE_OR",
    "RETIRE_RMBSMB",
    "RETIRE_SBC",
    "RETIRE_STACK", 
    "RETIRE_STORE",
    "RETIRE_TRBTSB",
    "RETIRE_INDJMP",
    "RETIRE_INCDEC",
// END
    NULL
};

struct {
    uint8_t opcode;
    int bit1, bit2;
    uint8_t op3; // top 3 bits
} opcodes[] = {
    { 0x72, RHS_ZP_IND, RETIRE_ADC, 0 }, // ADC ($zp)
    { 0x69, RHS_IMM,    RETIRE_ADC, 0 }, // ADC #imm
    { 0x65, RHS_ZP,     RETIRE_ADC, 0 }, // ADC $zp
    { 0x75, RHS_ZPX,    RETIRE_ADC, 0 }, // ADC zp,x
    { 0x6D, RHS_ABS16,  RETIRE_ADC, 0 }, // ADC $oper
    { 0x7D, RHS_ABSX,   RETIRE_ADC, 0 }, // ADC $oper,X
    { 0x79, RHS_ABSY,   RETIRE_ADC, 0 }, // ADC $oper,Y
    { 0x61, RHS_INDX,   RETIRE_ADC, 0 }, // ADC ($oper,X)
    { 0x71, RHS_INDY,   RETIRE_ADC, 0 }, // ADC ($oper),Y

    { 0x32, RHS_ZP_IND, RETIRE_AND, 0 }, // AND ($zp)
    { 0x29, RHS_IMM,    RETIRE_AND, 0 }, // AND #imm
    { 0x25, RHS_ZP,     RETIRE_AND, 0 }, // AND $zp
    { 0x35, RHS_ZPX,    RETIRE_AND, 0 }, // AND zp,x
    { 0x2D, RHS_ABS16,  RETIRE_AND, 0 }, // AND $oper
    { 0x3D, RHS_ABSX,   RETIRE_AND, 0 }, // AND $oper,X
    { 0x39, RHS_ABSY,   RETIRE_AND, 0 }, // AND $oper,Y
    { 0x21, RHS_INDX,   RETIRE_AND, 0 }, // AND ($oper,X)
    { 0x31, RHS_INDY,   RETIRE_AND, 0 }, // AND ($oper),Y

    { 0x06, RHS_ZP,     RETIRE_ASL_RMW, 1 }, // ASL $zp
    { 0x16, RHS_ZPX,    RETIRE_ASL_RMW, 1 }, // ASL zp,x
    { 0x0E, RHS_ABS16,  RETIRE_ASL_RMW, 1 }, // ASL $oper
    { 0x1E, RHS_ABSX,   RETIRE_ASL_RMW, 0 }, // ASL $oper,X

    { 0x0F,        0,   RETIRE_BBRBBS, 0 }, // BBR/BBS
    { 0x1F,        0,   RETIRE_BBRBBS, 0 }, // BBR/BBS
    { 0x2F,        0,   RETIRE_BBRBBS, 0 }, // BBR/BBS
    { 0x3F,        0,   RETIRE_BBRBBS, 0 }, // BBR/BBS
    { 0x4F,        0,   RETIRE_BBRBBS, 0 }, // BBR/BBS
    { 0x5F,        0,   RETIRE_BBRBBS, 0 }, // BBR/BBS
    { 0x6F,        0,   RETIRE_BBRBBS, 0 }, // BBR/BBS
    { 0x7F,        0,   RETIRE_BBRBBS, 0 }, // BBR/BBS
    { 0x8F,        0,   RETIRE_BBRBBS, 0 }, // BBR/BBS
    { 0x9F,        0,   RETIRE_BBRBBS, 0 }, // BBR/BBS
    { 0xAF,        0,   RETIRE_BBRBBS, 0 }, // BBR/BBS
    { 0xBF,        0,   RETIRE_BBRBBS, 0 }, // BBR/BBS
    { 0xCF,        0,   RETIRE_BBRBBS, 0 }, // BBR/BBS
    { 0xDF,        0,   RETIRE_BBRBBS, 0 }, // BBR/BBS
    { 0xEF,        0,   RETIRE_BBRBBS, 0 }, // BBR/BBS
    { 0xFF,        0,   RETIRE_BBRBBS, 0 }, // BBR/BBS

    { 0x24, RHS_ZP,     RETIRE_BIT, 1 }, // BIT $zp
    { 0x2C, RHS_ABS16,  RETIRE_BIT, 1 }, // BIT $oper
    { 0x89, RHS_IMM,    RETIRE_BIT, 0 }, // BIT #imm
    { 0x3C, RHS_ABSX,   RETIRE_BIT, 1 }, // BIT $oper,X
    { 0x34, RHS_ZPX,    RETIRE_BIT, 1 }, // BIT zp,x

    { 0x80, RHS_IMM,    RETIRE_BRANCH, 0 }, // BRA
    { 0x90, RHS_IMM,    RETIRE_BRANCH, 0 }, // BCC
    { 0xB0, RHS_IMM,    RETIRE_BRANCH, 0 }, // BCS
    { 0xF0, RHS_IMM,    RETIRE_BRANCH, 0 }, // BEQ
    { 0xD0, RHS_IMM,    RETIRE_BRANCH, 0 }, // BNE
    { 0x30, RHS_IMM,    RETIRE_BRANCH, 0 }, // BMI
    { 0x10, RHS_IMM,    RETIRE_BRANCH, 0 }, // BPL
    { 0x70, RHS_IMM,    RETIRE_BRANCH, 0 }, // BVS
    { 0x50, RHS_IMM,    RETIRE_BRANCH, 0 }, // BVC

    { 0xD2, RHS_ZP_IND, RETIRE_CMP, 0 }, // CMP ($zp)
    { 0xC9, RHS_IMM,    RETIRE_CMP, 0 }, // CMP #imm
    { 0xC5, RHS_ZP,     RETIRE_CMP, 0 }, // CMP $zp
    { 0xD5, RHS_ZPX,    RETIRE_CMP, 0 }, // CMP zp,x
    { 0xCD, RHS_ABS16,  RETIRE_CMP, 0 }, // CMP $oper
    { 0xDD, RHS_ABSX,   RETIRE_CMP, 0 }, // CMP $oper,X
    { 0xD9, RHS_ABSY,   RETIRE_CMP, 0 }, // CMP $oper,Y
    { 0xC1, RHS_INDX,   RETIRE_CMP, 0 }, // CMP ($oper,X)
    { 0xD1, RHS_INDY,   RETIRE_CMP, 0 }, // CMP ($oper),Y
    { 0xE0, RHS_IMM,    RETIRE_CMP, 1 }, // CPX #imm
    { 0xE4, RHS_ZP,     RETIRE_CMP, 1 }, // CPX $zp
    { 0xEC, RHS_ABS16,  RETIRE_CMP, 1 }, // CPX $oper
    { 0xC0, RHS_IMM,    RETIRE_CMP, 2 }, // CPY #imm
    { 0xC4, RHS_ZP,     RETIRE_CMP, 2 }, // CPY $zp
    { 0xCC, RHS_ABS16,  RETIRE_CMP, 2 }, // CPY $oper

    { 0xC6, RHS_ZP,     RETIRE_INCDEC_RMW, 2+1 }, // DEC $zp
    { 0xD6, RHS_ZPX,    RETIRE_INCDEC_RMW, 2+1 }, // DEC zp,y
    { 0xCE, RHS_ABS16,  RETIRE_INCDEC_RMW, 2+1 }, // DEC $oper
    { 0xDE, RHS_ABSX,   RETIRE_INCDEC_RMW, 1 }, // DEC $oper,X

    { 0xE6, RHS_ZP,     RETIRE_INCDEC_RMW, 2 }, // INC $zp
    { 0xF6, RHS_ZPX,    RETIRE_INCDEC_RMW, 2 }, // INC zp,y
    { 0xEE, RHS_ABS16,  RETIRE_INCDEC_RMW, 2 }, // INC $oper
    { 0xFE, RHS_ABSX,   RETIRE_INCDEC_RMW, 0 }, // INC $oper,X

    { 0x3A,        0,   RETIRE_INCDEC, 0 }, // DEC A
    { 0xCA,        0,   RETIRE_INCDEC, 1 }, // DEX
    { 0x88,        0,   RETIRE_INCDEC, 2 }, // DEY
    { 0x1A,        0,   RETIRE_INCDEC, 3 }, // INC A
    { 0xE8,        0,   RETIRE_INCDEC, 4 }, // INX
    { 0xC8,        0,   RETIRE_INCDEC, 5 }, // INY

    { 0x52, RHS_ZP_IND, RETIRE_EOR, 0 }, // EOR ($zp)
    { 0x49, RHS_IMM,    RETIRE_EOR, 0 }, // EOR #imm
    { 0x45, RHS_ZP,     RETIRE_EOR, 0 }, // EOR $zp
    { 0x55, RHS_ZPX,    RETIRE_EOR, 0 }, // EOR zp,x
    { 0x4D, RHS_ABS16,  RETIRE_EOR, 0 }, // EOR $oper
    { 0x5D, RHS_ABSX,   RETIRE_EOR, 0 }, // EOR $oper,X
    { 0x59, RHS_ABSY,   RETIRE_EOR, 0 }, // EOR $oper,Y
    { 0x41, RHS_INDX,   RETIRE_EOR, 0 }, // EOR ($oper,X)
    { 0x51, RHS_INDY,   RETIRE_EOR, 0 }, // EOR ($oper),Y

    { 0xB2, RHS_ZP_IND, RETIRE_LOAD, 0 }, // LDA ($zp)
    { 0xA9, RHS_IMM,    RETIRE_LOAD, 0 }, // LDA #imm
    { 0xA5, RHS_ZP,     RETIRE_LOAD, 0 }, // LDA $zp
    { 0xB5, RHS_ZPX,    RETIRE_LOAD, 0 }, // LDA zp,x
    { 0xAD, RHS_ABS16,  RETIRE_LOAD, 0 }, // LDA $oper
    { 0xBD, RHS_ABSX,   RETIRE_LOAD, 0 }, // LDA $oper,X
    { 0xB9, RHS_ABSY,   RETIRE_LOAD, 0 }, // LDA $oper,Y
    { 0xA1, RHS_INDX,   RETIRE_LOAD, 0 }, // LDA ($oper,X)
    { 0xB1, RHS_INDY,   RETIRE_LOAD, 0 }, // LDA ($oper),Y

    { 0xA2, RHS_IMM,    RETIRE_LOAD, 1 }, // LDX #imm
    { 0xA6, RHS_ZP,     RETIRE_LOAD, 1 }, // LDX $zp
    { 0xB6, RHS_ZPY,    RETIRE_LOAD, 1 }, // LDX zp,y
    { 0xAE, RHS_ABS16,  RETIRE_LOAD, 1 }, // LDX $oper
    { 0xBE, RHS_ABSY,   RETIRE_LOAD, 1 }, // LDX $oper,Y

    { 0xA0, RHS_IMM,    RETIRE_LOAD, 2 }, // LDY #imm
    { 0xA4, RHS_ZP,     RETIRE_LOAD, 2 }, // LDY $zp
    { 0xB4, RHS_ZPX,    RETIRE_LOAD, 2 }, // LDY zp,x
    { 0xAC, RHS_ABS16,  RETIRE_LOAD, 2 }, // LDY $oper
    { 0xBC, RHS_ABSX,   RETIRE_LOAD, 2 }, // LDY $oper,X

    { 0x46, RHS_ZP,     RETIRE_LSR, 1 }, // LSR $zp
    { 0x56, RHS_ZPX,    RETIRE_LSR, 1 }, // LSR zp,x
    { 0x4E, RHS_ABS16,  RETIRE_LSR, 1 }, // LSR $oper
    { 0x5E, RHS_ABSX,   RETIRE_LSR, 0 }, // LSR $oper,X

    { 0x12, RHS_ZP_IND, RETIRE_OR, 0 }, // OR ($zp)
    { 0x09, RHS_IMM,    RETIRE_OR, 0 }, // OR #imm
    { 0x05, RHS_ZP,     RETIRE_OR, 0 }, // OR $zp
    { 0x15, RHS_ZPX,    RETIRE_OR, 0 }, // OR zp,x
    { 0x0D, RHS_ABS16,  RETIRE_OR, 0 }, // OR $oper
    { 0x1D, RHS_ABSX,   RETIRE_OR, 0 }, // OR $oper,X
    { 0x19, RHS_ABSY,   RETIRE_OR, 0 }, // OR $oper,Y
    { 0x01, RHS_INDX,   RETIRE_OR, 0 }, // OR ($oper,X)
    { 0x11, RHS_INDY,   RETIRE_OR, 0}, // OR ($oper),Y

    { 0x26, RHS_ZP,     RETIRE_ASL_RMW, 1 }, // ROL $zp
    { 0x36, RHS_ZPX,    RETIRE_ASL_RMW, 1 }, // ROL zp,x
    { 0x2E, RHS_ABS16,  RETIRE_ASL_RMW, 1 }, // ROL $oper
    { 0x3E, RHS_ABSX,   RETIRE_ASL_RMW, 0 }, // ROL $oper,X

    { 0x66, RHS_ZP,     RETIRE_LSR, 1 }, // ROR $zp
    { 0x76, RHS_ZPX,    RETIRE_LSR, 1 }, // ROR zp,x
    { 0x6E, RHS_ABS16,  RETIRE_LSR, 1 }, // ROR $oper
    { 0x7E, RHS_ABSX,   RETIRE_LSR, 0 }, // ROR $oper,X

    { 0x07,        0,   RETIRE_RMBSMB, 0 }, // RMB/SMB
    { 0x17,        0,   RETIRE_RMBSMB, 0 }, // RMB/SMB
    { 0x27,        0,   RETIRE_RMBSMB, 0 }, // RMB/SMB
    { 0x37,        0,   RETIRE_RMBSMB, 0 }, // RMB/SMB
    { 0x47,        0,   RETIRE_RMBSMB, 0 }, // RMB/SMB
    { 0x57,        0,   RETIRE_RMBSMB, 0 }, // RMB/SMB
    { 0x67,        0,   RETIRE_RMBSMB, 0 }, // RMB/SMB
    { 0x77,        0,   RETIRE_RMBSMB, 0 }, // RMB/SMB
    { 0x87,        0,   RETIRE_RMBSMB, 0 }, // RMB/SMB
    { 0x97,        0,   RETIRE_RMBSMB, 0 }, // RMB/SMB
    { 0xA7,        0,   RETIRE_RMBSMB, 0 }, // RMB/SMB
    { 0xB7,        0,   RETIRE_RMBSMB, 0 }, // RMB/SMB
    { 0xC7,        0,   RETIRE_RMBSMB, 0 }, // RMB/SMB
    { 0xD7,        0,   RETIRE_RMBSMB, 0 }, // RMB/SMB
    { 0xE7,        0,   RETIRE_RMBSMB, 0 }, // RMB/SMB
    { 0xF7,        0,   RETIRE_RMBSMB, 0 }, // RMB/SMB

    { 0xF2, RHS_ZP_IND, RETIRE_SBC, 0 }, // SBC ($zp)
    { 0xE9, RHS_IMM,    RETIRE_SBC, 0 }, // SBC #imm
    { 0xE5, RHS_ZP,     RETIRE_SBC, 0 }, // SBC $zp
    { 0xF5, RHS_ZPX,    RETIRE_SBC, 0 }, // SBC zp,x
    { 0xED, RHS_ABS16,  RETIRE_SBC, 0 }, // SBC $oper
    { 0xFD, RHS_ABSX,   RETIRE_SBC, 0 }, // SBC $oper,X
    { 0xF9, RHS_ABSY,   RETIRE_SBC, 0 }, // SBC $oper,Y
    { 0xE1, RHS_INDX,   RETIRE_SBC, 0 }, // SBC ($oper,X)
    { 0xF1, RHS_INDY,   RETIRE_SBC, 0 }, // SBC ($oper),Y

    { 0x48, 0,        RETIRE_STACK, 0 }, // PHA
    { 0x08, 0,        RETIRE_STACK, 1 }, // PHP
    { 0xDA, 0,        RETIRE_STACK, 2 }, // PHX
    { 0x5A, 0,        RETIRE_STACK, 3 }, // PHY
    { 0x68, 0,        RETIRE_STACK, 4+0 }, // PLA
    { 0x28, 0,        RETIRE_STACK, 4+1 }, // PLP
    { 0xFA, 0,        RETIRE_STACK, 4+2 }, // PLX
    { 0x7A, 0,        RETIRE_STACK, 4+3 }, // PLY

    { 0x92, RHS_ZP_IND, RETIRE_STORE, 4+0 }, // STA ($zp)
    { 0x85, RHS_ZP,     RETIRE_STORE, 4+0 }, // STA $zp
    { 0x95, RHS_ZPX,    RETIRE_STORE, 4+0 }, // STA zp,x
    { 0x8D, RHS_ABS16,  RETIRE_STORE, 4+0 }, // STA $oper
    { 0x9D, RHS_ABSX,   RETIRE_STORE, 0 }, // STA $oper,X
    { 0x99, RHS_ABSY,   RETIRE_STORE, 0 }, // STA $oper,Y
    { 0x81, RHS_INDX,   RETIRE_STORE, 0 }, // STA ($oper,X)
    { 0x91, RHS_INDY,   RETIRE_STORE, 0 }, // STA ($oper),Y

    { 0x86, RHS_ZP,     RETIRE_STORE, 4+1 }, // STX $zp
    { 0x96, RHS_ZPY,    RETIRE_STORE, 4+1 }, // STX zp,y
    { 0x8E, RHS_ABS16,  RETIRE_STORE, 4+1 }, // STX $oper

    { 0x84, RHS_ZP,     RETIRE_STORE, 4+2 }, // STY $zp
    { 0x94, RHS_ZPX,    RETIRE_STORE, 4+2 }, // STY zp,x
    { 0x8C, RHS_ABS16,  RETIRE_STORE, 4+2 }, // STY $oper

    { 0x64, RHS_ZP,     RETIRE_STORE, 4+3 }, // STZ $zp
    { 0x74, RHS_ZPX,    RETIRE_STORE, 4+3 }, // STZ zp,x
    { 0x9C, RHS_ABS16,  RETIRE_STORE, 4+3 }, // STZ $oper
    { 0x9E, RHS_ABSX,   RETIRE_STORE, 3 },   // STZ $oper,X

    { 0x1C, RHS_ABS16,  RETIRE_TRBTSB, 1 }, // TRB $oper
    { 0x14, RHS_ZP,     RETIRE_TRBTSB, 1 }, // TRB $zp
    { 0x0C, RHS_ABS16,  RETIRE_TRBTSB, 0 }, // TSB $oper
    { 0x04, RHS_ZP,     RETIRE_TRBTSB, 0 }, // TSB $zp

// opcodes using RHS_ macros
    { 0x7C, RHS_ABSX,   RETIRE_INDJMP, 0 }, // JMP (abs,X)
    { 0x6C, RHS_ABS16,  RETIRE_INDJMP, 0 }, // JMP ($oper)

};

int main(void)
{
    FILE *f;
    uint32_t rom[256], x, y, z;

    printf("Using %d bits...\n", TOP_BIT-1);

    // build the memory
    memset(rom, 0, sizeof rom);
    for (x = 0; x < (sizeof(opcodes)/sizeof(opcodes[0])); x++) {
        if (opcodes[x].bit1) {
            rom[opcodes[x].opcode] = 1UL << (opcodes[x].bit1 - 1);
        }
        if (opcodes[x].bit2) {
            rom[opcodes[x].opcode] |= 1UL << (opcodes[x].bit2 - 1);
        }
        rom[opcodes[x].opcode] |= (uint32_t)opcodes[x].op3 << 29;
    }

    // emit the ROM
    f = fopen("65c02_x2_rom.vh", "w");
    fprintf(f, "initial begin\n");
    for (x = 0; x < 256; x++) {
        fprintf(f, "\tdecoder_rom[%d] = 32'h%08x;\n", x, rom[x]);
    }
    fprintf(f, "end\n");
    fclose(f);

    // emit the ROM
    f = fopen("65c02_x2_rom.hex", "w");
    for (x = 0; x < 256; x++) {
        fprintf(f, "%08x\n", rom[x]);
    }
    fclose(f);

    // emit the bits
    f = fopen("65c02_x2_bits.vh", "w");
    for (x = 1; bitnames[x]; x++) {
        fprintf(f, "`define DECODER_%s %d\n", bitnames[x], x-1);
    }
    fclose(f);
}