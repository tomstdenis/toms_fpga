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
  RHS_ABS16,
  RHS_ABSX,
  RHS_ABSY,
  RHS_INDX,
  RHS_INDY,
// RETIRE bits 
  RETIRE_ADC,
  RETIRE_AND,
  RETIRE_ASL_RMW,
  RETIRE_BIT,
  RETIRE_BRANCH,
  RETIRE_CMP,
  RETIRE_EOR,
  RETIRE_OR,
  RETIRE_SBC,


  TOP_BIT
};

const char *bitnames[] = {
    "NONE", // don't emit this bro
// RHS bits
    "RHS_ZP_IND",
    "RHS_IMM",
    "RHS_ZP",
    "RHS_ZPX",
    "RHS_ABS16",
    "RHS_ABSX",
    "RHS_ABSY",
    "RHS_INDX",
    "RHS_INDY",
// RETIRE bits
    "RETIRE_ADC",
    "RETIRE_AND",
    "RETIRE_ASL_RMW",
    "RETIRE_BIT",
    "RETIRE_BRANCH",
    "RETIRE_CMP",
    "RETIRE_EOR",
    "RETIRE_OR",
    "RETIRE_SBC",
// END
    NULL
};

struct {
    uint8_t opcode;
    int bit1, bit2;
    uint8_t op2; // top 2 bits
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

    { 0x52, RHS_ZP_IND, RETIRE_EOR, 0 }, // EOR ($zp)
    { 0x49, RHS_IMM,    RETIRE_EOR, 0 }, // EOR #imm
    { 0x45, RHS_ZP,     RETIRE_EOR, 0 }, // EOR $zp
    { 0x55, RHS_ZPX,    RETIRE_EOR, 0 }, // EOR zp,x
    { 0x4D, RHS_ABS16,  RETIRE_EOR, 0 }, // EOR $oper
    { 0x5D, RHS_ABSX,   RETIRE_EOR, 0 }, // EOR $oper,X
    { 0x59, RHS_ABSY,   RETIRE_EOR, 0 }, // EOR $oper,Y
    { 0x41, RHS_INDX,   RETIRE_EOR, 0 }, // EOR ($oper,X)
    { 0x51, RHS_INDY,   RETIRE_EOR, 0 }, // EOR ($oper),Y

    { 0x12, RHS_ZP_IND, RETIRE_OR, 0 }, // OR ($zp)
    { 0x09, RHS_IMM,    RETIRE_OR, 0 }, // OR #imm
    { 0x05, RHS_ZP,     RETIRE_OR, 0 }, // OR $zp
    { 0x15, RHS_ZPX,    RETIRE_OR, 0 }, // OR zp,x
    { 0x0D, RHS_ABS16,  RETIRE_OR, 0 }, // OR $oper
    { 0x1D, RHS_ABSX,   RETIRE_OR, 0 }, // OR $oper,X
    { 0x19, RHS_ABSY,   RETIRE_OR, 0 }, // OR $oper,Y
    { 0x01, RHS_INDX,   RETIRE_OR, 0 }, // OR ($oper,X)
    { 0x11, RHS_INDY,   RETIRE_OR, 0}, // OR ($oper),Y

    { 0xF2, RHS_ZP_IND, RETIRE_SBC, 0 }, // SBC ($zp)
    { 0xE9, RHS_IMM,    RETIRE_SBC, 0 }, // SBC #imm
    { 0xE5, RHS_ZP,     RETIRE_SBC, 0 }, // SBC $zp
    { 0xF5, RHS_ZPX,    RETIRE_SBC, 0 }, // SBC zp,x
    { 0xED, RHS_ABS16,  RETIRE_SBC, 0 }, // SBC $oper
    { 0xFD, RHS_ABSX,   RETIRE_SBC, 0 }, // SBC $oper,X
    { 0xF9, RHS_ABSY,   RETIRE_SBC, 0 }, // SBC $oper,Y
    { 0xE1, RHS_INDX,   RETIRE_SBC, 0 }, // SBC ($oper,X)
    { 0xF1, RHS_INDY,   RETIRE_SBC, 0 }, // SBC ($oper),Y

    { 0x06, RHS_ZP,     RETIRE_ASL_RMW, 0 }, // ASL $zp
    { 0x16, RHS_ZPX,    RETIRE_ASL_RMW, 0 }, // ASL zp,x
    { 0x0E, RHS_ABS16,  RETIRE_ASL_RMW, 0 }, // ASL $oper
    { 0x1E, RHS_ABSX,   RETIRE_ASL_RMW, 1 }, // ASL $oper,X
};

int main(void)
{
    FILE *f;
    uint32_t rom[256], x, y, z;

    printf("Using %d bits...\n", TOP_BIT);

    // build the memory
    memset(rom, 0, sizeof rom);
    for (x = 0; x < (sizeof(opcodes)/sizeof(opcodes[0])); x++) {
        if (opcodes[x].bit1) {
            rom[opcodes[x].opcode] = 1UL << (opcodes[x].bit1 - 1);
        }
        if (opcodes[x].bit2) {
            rom[opcodes[x].opcode] |= 1UL << (opcodes[x].bit2 - 1);
        }
        rom[opcodes[x].opcode] |= (uint32_t)opcodes[x].op2 << 30;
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
    fprintf(f, "initial begin\n");
    for (x = 0; x < 256; x++) {
        fprintf(f, "%08x;\n", rom[x]);
    }
    fprintf(f, "end\n");
    fclose(f);

    // emit the bits
    f = fopen("65c02_x2_bits.vh", "w");
    for (x = 1; bitnames[x]; x++) {
        fprintf(f, "`define DECODER_%s %d\n", bitnames[x], x-1);
    }
    fclose(f);
}