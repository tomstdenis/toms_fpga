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
  RETIRE_EOR,
  RETIRE_OR,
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
    "RETIRE_EOR",
    "RETIRE_OR",
// END
    NULL
};

struct {
    uint8_t opcode;
    int bit1, bit2;
} opcodes[] = {
    { 0x72, RHS_ZP_IND, RETIRE_ADC }, // ADC ($zp)
    { 0x69, RHS_IMM,    RETIRE_ADC }, // ADC #imm
    { 0x65, RHS_ZP,     RETIRE_ADC }, // ADC $zp
    { 0x75, RHS_ZPX,    RETIRE_ADC }, // ADC zp,x
    { 0x6D, RHS_ABS16,  RETIRE_ADC }, // ADC $oper
    { 0x7D, RHS_ABSX,   RETIRE_ADC }, // ADC $oper,X
    { 0x79, RHS_ABSY,   RETIRE_ADC }, // ADC $oper,Y
    { 0x61, RHS_INDX,   RETIRE_ADC }, // ADC ($oper,X)
    { 0x71, RHS_INDY,   RETIRE_ADC }, // ADC ($oper),Y

    { 0x32, RHS_ZP_IND, RETIRE_AND }, // AND ($zp)
    { 0x29, RHS_IMM,    RETIRE_AND }, // AND #imm
    { 0x25, RHS_ZP,     RETIRE_AND }, // AND $zp
    { 0x35, RHS_ZPX,    RETIRE_AND }, // AND zp,x
    { 0x2D, RHS_ABS16,  RETIRE_AND }, // AND $oper
    { 0x3D, RHS_ABSX,   RETIRE_AND }, // AND $oper,X
    { 0x39, RHS_ABSY,   RETIRE_AND }, // AND $oper,Y
    { 0x21, RHS_INDX,   RETIRE_AND }, // AND ($oper,X)
    { 0x31, RHS_INDY,   RETIRE_AND }, // AND ($oper),Y

    { 0x52, RHS_ZP_IND, RETIRE_EOR }, // EOR ($zp)
    { 0x49, RHS_IMM,    RETIRE_EOR }, // EOR #imm
    { 0x45, RHS_ZP,     RETIRE_EOR }, // EOR $zp
    { 0x55, RHS_ZPX,    RETIRE_EOR }, // EOR zp,x
    { 0x4D, RHS_ABS16,  RETIRE_EOR }, // EOR $oper
    { 0x5D, RHS_ABSX,   RETIRE_EOR }, // EOR $oper,X
    { 0x59, RHS_ABSY,   RETIRE_EOR }, // EOR $oper,Y
    { 0x41, RHS_INDX,   RETIRE_EOR }, // EOR ($oper,X)
    { 0x51, RHS_INDY,   RETIRE_EOR }, // EOR ($oper),Y

    { 0x12, RHS_ZP_IND, RETIRE_OR }, // OR ($zp)
    { 0x09, RHS_IMM,    RETIRE_OR }, // OR #imm
    { 0x05, RHS_ZP,     RETIRE_OR }, // OR $zp
    { 0x15, RHS_ZPX,    RETIRE_OR }, // OR zp,x
    { 0x0D, RHS_ABS16,  RETIRE_OR }, // OR $oper
    { 0x1D, RHS_ABSX,   RETIRE_OR }, // OR $oper,X
    { 0x19, RHS_ABSY,   RETIRE_OR }, // OR $oper,Y
    { 0x01, RHS_INDX,   RETIRE_OR }, // OR ($oper,X)
    { 0x11, RHS_INDY,   RETIRE_OR }, // OR ($oper),Y

};

int main(void)
{
    FILE *f;
    uint32_t rom[256], x, y, z;

    // build the memory
    memset(rom, 0, sizeof rom);
    for (x = 0; x < (sizeof(opcodes)/sizeof(opcodes[0])); x++) {
        if (opcodes[x].bit1) {
            rom[opcodes[x].opcode] = 1UL << (opcodes[x].bit1 - 1);
        }
        if (opcodes[x].bit2) {
            rom[opcodes[x].opcode] |= 1UL << (opcodes[x].bit2 - 1);
        }
    }

    // emit the ROM
    f = fopen("65c02_x2_rom.vh", "w");
    fprintf(f, "initial begin\n");
    for (x = 0; x < 256; x++) {
        fprintf(f, "\tdecoder_rom[%d] = 32'h%08x;\n", x, rom[x]);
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