#if !defined(CPU_6502_H) && defined(ENABLE)
#define CPU_6502_H

#ifdef CPU_6502

static struct {
	uint8_t regA, regX, regY, regSR, regSP, ints;
	uint16_t regPC, oldPC;
} cpu6502;

// cpu6502_count cpu cycles you can comment this out if you want
void cpu6502_count(uint8_t c) { cpu_cycles += c; }

//#define TRACE
//#define HOSTPC

#ifdef TRACE
#ifdef HOSTPC
#include <ncurses.h>
void trace_6502(void)
{
	fprintf(logfile, "CPU: {PC=%04x,A=%02x,X=%02x,Y=%02X,SR=%02x,SP=%02x}\n",
		cpu6502.regPC, cpu6502.regA, cpu6502.regX, cpu6502.regY, cpu6502.regSR, cpu6502.regSP);
}
#else
void trace_6502(void)
{
}
#endif
#endif

#define FLAGS_N 0x80
#define FLAGS_V 0x40
#define FLAGS_B 0x10
#define FLAGS_D 0x08
#define FLAGS_I 0x04
#define FLAGS_Z 0x02
#define FLAGS_C 0x01

void reset_6502(void)
{
	memset(&cpu6502, 0, sizeof cpu6502);
	cpu6502.regSR |= FLAGS_D; // decimal mode flag is default on reset
	cpu6502.ints |= CPU_SIG_RESET;
	cpu6502.regSP = 0xFF;
}

void jump_6502(cache_addr_t target)
{
	cpu6502.regPC = target;
}

void init_6502()
{
	reset_6502();
}

void int_6502(uint8_t sig)
{
	cpu6502.ints |= sig;
}

// --- Stack Helpers ---

static inline void push_byte(uint8_t val)
{
	cache_write_byte(0x100 + (cpu6502.regSP-- & 0xFF), val);
}

static inline uint8_t pop_byte(void)
{
	return cache_read_byte(0x100 + (++cpu6502.regSP & 0xFF));
}

// --- Addressing Mode Producers (with cycle counting) ---
// page_penalty = 1 for read ops (4/5 or 5/6 cycles)
// page_penalty = 0 for store/RMW ops (always takes the extra cycle: 5 or 6 cycles)

static inline uint16_t addr_zp(void)
{
	cpu6502_count(3);
	return cache_read_byte(cpu6502.regPC++);
}

static inline uint16_t addr_zpx(void)
{
	cpu6502_count(4);
	return (cache_read_byte(cpu6502.regPC++) + cpu6502.regX) & 0xFF;
}

static inline uint16_t addr_zpy(void)
{
	cpu6502_count(4);
	return (cache_read_byte(cpu6502.regPC++) + cpu6502.regY) & 0xFF;
}

static inline uint16_t addr_abs(void)
{
	uint16_t a = cache_read_word(cpu6502.regPC);
	cpu6502.regPC += 2;
	cpu6502_count(4);
	return a;
}

static inline uint16_t addr_absx(uint8_t page_penalty)
{
	uint16_t base = cache_read_word(cpu6502.regPC);
	uint16_t eff = base + cpu6502.regX;
	cpu6502.regPC += 2;
	if (!page_penalty || ((base ^ eff) & 0xFF00)) {
		cpu6502_count(5);
	} else {
		cpu6502_count(4);
	}
	return eff;
}

static inline uint16_t addr_absy(uint8_t page_penalty)
{
	uint16_t base = cache_read_word(cpu6502.regPC);
	uint16_t eff = base + cpu6502.regY;
	cpu6502.regPC += 2;
	if (!page_penalty || ((base ^ eff) & 0xFF00)) {
		cpu6502_count(5);
	} else {
		cpu6502_count(4);
	}
	return eff;
}

static inline uint16_t addr_indx(void) // ($oper,X)
{
	cpu6502_count(6);
	return cache_read_word((cache_read_byte(cpu6502.regPC++) + cpu6502.regX) & 0xFF);
}

static inline uint16_t addr_indy(uint8_t page_penalty) // ($oper),Y
{
	uint16_t base = cache_read_word(cache_read_byte(cpu6502.regPC++));
	uint16_t eff = base + cpu6502.regY;
	if (!page_penalty || ((base ^ eff) & 0xFF00)) {
		cpu6502_count(6);
	} else {
		cpu6502_count(5);
	}
	return eff;
}

static inline uint16_t addr_ind_zp(void) // WDC65C02 ($zp)
{
	cpu6502_count(5);
	return cache_read_word(cache_read_byte(cpu6502.regPC++));
}

// --- RHS Value Producers ---

static inline uint8_t rhs_imm(void)    { cpu6502_count(2); return cache_read_byte(cpu6502.regPC++); }
static inline uint8_t rhs_zp(void)     { return cache_read_byte(addr_zp()); }
static inline uint8_t rhs_zpx(void)    { return cache_read_byte(addr_zpx()); }
static inline uint8_t rhs_zpy(void)    { return cache_read_byte(addr_zpy()); }
static inline uint8_t rhs_abs(void)    { return cache_read_byte(addr_abs()); }
static inline uint8_t rhs_absx(void)   { return cache_read_byte(addr_absx(1)); }
static inline uint8_t rhs_absy(void)   { return cache_read_byte(addr_absy(1)); }
static inline uint8_t rhs_indx(void)   { return cache_read_byte(addr_indx()); }
static inline uint8_t rhs_indy(void)   { return cache_read_byte(addr_indy(1)); }
static inline uint8_t rhs_ind_zp(void) { return cache_read_byte(addr_ind_zp()); }

// --- Flag & ALU Helpers ---

static void update_NZ(uint8_t val)
{
	cpu6502.regSR &= ~(FLAGS_N | FLAGS_Z);
	cpu6502.regSR |= (val & FLAGS_N);
	cpu6502.regSR |= ((val & 0xFF) ? 0x00 : FLAGS_Z);
}

static void update_NZC(uint16_t val)
{
	cpu6502.regSR &= ~(FLAGS_N | FLAGS_Z | FLAGS_C);
	cpu6502.regSR |= (val & FLAGS_N);
	cpu6502.regSR |= ((val & 0xFF) ? 0x00 : FLAGS_Z);
	cpu6502.regSR |= ((val & 0x100) ? FLAGS_C : 0);
}

static void update_NZCV(uint16_t val, uint8_t val1, uint8_t val2)
{
	cpu6502.regSR &= ~(FLAGS_N | FLAGS_V | FLAGS_Z | FLAGS_C);
	cpu6502.regSR |= (val & FLAGS_N);
	cpu6502.regSR |= ((val & 0xFF) ? 0x00 : FLAGS_Z);
	cpu6502.regSR |= ((val & 0x100) >> 8);
	cpu6502.regSR |= ((val1 ^ val2 ^ 0x80) & (val1 ^ val) & 0x80) >> 1;
}

static void update_cmp(uint16_t diff)
{
	cpu6502.regSR &= ~(FLAGS_N | FLAGS_Z | FLAGS_C);
	cpu6502.regSR |= (diff & FLAGS_N);
	cpu6502.regSR |= ((diff & 0xFF) ? 0 : FLAGS_Z);
	cpu6502.regSR |= ((diff & 0x100) ? 0 : FLAGS_C);
}

static void do_adc(uint8_t val2)
{
	uint8_t val1 = cpu6502.regA;
	uint16_t res;
	if (cpu6502.regSR & FLAGS_D) {
		uint16_t res2;
		res = (val1 & 0xF) + (val2 & 0xF) + (cpu6502.regSR & FLAGS_C);
		if (res > 9) {
			res -= 10;
			res2 = 1;
		} else {
			res2 = 0;
		}
		res2 = (val1 >> 4) + (val2 >> 4) + res2;
		if (res2 > 9) {
			res2 -= 10;
			cpu6502.regSR |= FLAGS_C;
		} else {
			cpu6502.regSR &= ~FLAGS_C;
		}
		cpu6502.regA = (res2 << 4) | res;
		update_NZ(cpu6502.regA);
	} else {
		res = (uint16_t)val1 + val2 + (cpu6502.regSR & FLAGS_C);
		cpu6502.regA = res;
		update_NZCV(res, val1, val2);
	}
}

static void do_sbc(uint8_t val2)
{
	uint8_t val1 = cpu6502.regA;
	uint16_t res;
	if (cpu6502.regSR & FLAGS_D) {
		uint16_t res2;
		res = (val1 & 0xF) - (val2 & 0xF) - (1 ^ (cpu6502.regSR & FLAGS_C));
		if (res > 9) {
			res += 10; res2 = 1;
		} else {
			res2 = 0;
		}
		res2 = (val1 >> 4) - (val2 >> 4) - res2;
		if (res2 > 9) {
			res2 += 10; cpu6502.regSR &= ~FLAGS_C;
		} else {
			cpu6502.regSR |= FLAGS_C;
		}
		cpu6502.regA = (res2 << 4) | res;
		update_NZ(cpu6502.regA);
	} else {
		res = (uint16_t)val1 - val2 - (1 ^ (cpu6502.regSR & FLAGS_C));
		cpu6502.regA = res;
		update_NZCV(res ^ 0x100, val1, ~val2);
	}
}

static inline void do_bit(uint8_t val)
{
	cpu6502.regSR &= ~(FLAGS_N | FLAGS_V | FLAGS_Z);
	cpu6502.regSR |= (cpu6502.regA & val) ? 0 : FLAGS_Z;
	cpu6502.regSR |= (val & 0x80) ? FLAGS_N : 0;
	cpu6502.regSR |= (val & 0x40) ? FLAGS_V : 0;
}

static inline void do_branch(uint8_t cond)
{
	if (cond) {
		uint16_t rel = (uint16_t)(cache_read_byte(cpu6502.regPC++) ^ 0x80) - 0x80;
		uint16_t oldPC = cpu6502.regPC;
		cpu6502.regPC += rel;
		cpu6502_count(((oldPC ^ cpu6502.regPC) & 0xFF00) ? 4 : 3);
	} else {
		++cpu6502.regPC;
		cpu6502_count(2);
	}
}

// --- Read-Modify-Write Memory Helpers (+2 cycles over base addr_*) ---

static inline void do_asl_mem(uint16_t addr)
{
	uint16_t res = (uint16_t)cache_read_byte(addr) << 1;
	cache_write_byte(addr, res);
	update_NZC(res);
	cpu6502_count(2);
}

static inline void do_lsr_mem(uint16_t addr)
{
	uint16_t orig = cache_read_byte(addr);
	uint8_t val = orig >> 1;
	cache_write_byte(addr, val);
	update_NZC(val | ((orig << 8) & 0x100));
	cpu6502_count(2);
}

static inline void do_rol_mem(uint16_t addr)
{
	uint16_t res = ((uint16_t)cache_read_byte(addr) << 1) | (cpu6502.regSR & FLAGS_C);
	cache_write_byte(addr, res);
	update_NZC(res);
	cpu6502_count(2);
}

static inline void do_ror_mem(uint16_t addr)
{
	uint16_t orig = cache_read_byte(addr);
	uint8_t val = (orig >> 1) | (((uint16_t)cpu6502.regSR & FLAGS_C) << 7);
	cache_write_byte(addr, val);
	update_NZC(val | ((orig & 1) << 8));
	cpu6502_count(2);
}

static inline void do_dec_mem(uint16_t addr)
{
	uint8_t res = cache_read_byte(addr) - 1;
	cache_write_byte(addr, res);
	update_NZ(res);
	cpu6502_count(2);
}

static inline void do_inc_mem(uint16_t addr)
{
	uint8_t res = cache_read_byte(addr) + 1;
	cache_write_byte(addr, res);
	update_NZ(res);
	cpu6502_count(2);
}

static inline void do_trb_mem(uint16_t addr)
{
	uint8_t val = cache_read_byte(addr);
	cpu6502.regSR &= ~FLAGS_Z;
	cpu6502.regSR |= (cpu6502.regA & val) ? 0 : FLAGS_Z;
	cache_write_byte(addr, val & ~cpu6502.regA);
	cpu6502_count(2);
}

static inline void do_tsb_mem(uint16_t addr)
{
	uint8_t val = cache_read_byte(addr);
	cpu6502.regSR &= ~FLAGS_Z;
	cpu6502.regSR |= (cpu6502.regA & val) ? 0 : FLAGS_Z;
	cache_write_byte(addr, val | cpu6502.regA);
	cpu6502_count(2);
}

// --- Main Execution Loop ---

void step_6502(uint16_t steps)
{
	uint16_t res, addr;
	uint8_t val1, opcode;

	while (steps--) {
		// handle interrupts
		if (cpu6502.ints & CPU_SIG_NMI) {
			cpu6502.ints &= ~CPU_SIG_NMI;
			push_byte(cpu6502.regPC >> 8);
			push_byte(cpu6502.regPC & 0xFF);
			push_byte(cpu6502.regSR);
			cpu6502.regPC = cache_read_word(0xFFFA);
		} else if (cpu6502.ints & CPU_SIG_RESET) {
			cpu6502.ints &= ~CPU_SIG_RESET;
			cpu6502.regPC = cache_read_word(0xFFFC);
		} else if ((cpu6502.ints & CPU_SIG_IRQ) && !(cpu6502.regSR & FLAGS_I)) {
			cpu6502.ints &= ~CPU_SIG_IRQ;
			push_byte(cpu6502.regPC >> 8);
			push_byte(cpu6502.regPC & 0xFF);
			push_byte(cpu6502.regSR);
			cpu6502.regPC = cache_read_word(0xFFFE);
		}

	#ifdef TRACE
		trace_6502();
	#endif

		opcode = cache_read_byte(cpu6502.regPC++);

		switch (opcode) {
			default:
				#ifdef HOSTPC
				#ifdef TRACE
				fprintf(logfile, "CPU: Unhandled opcode 0x%02x\n", opcode);
				#endif
				#endif
				break;

			// ADC
			case 0x72: do_adc(rhs_ind_zp()); break; // WDC65C02 ADC ($zp)
			case 0x69: do_adc(rhs_imm());    break; // ADC #oper
			case 0x65: do_adc(rhs_zp());     break; // ADC $zp
			case 0x75: do_adc(rhs_zpx());    break; // ADC zp,X
			case 0x6D: do_adc(rhs_abs());    break; // ADC $oper
			case 0x7D: do_adc(rhs_absx());   break; // ADC $oper,X
			case 0x79: do_adc(rhs_absy());   break; // ADC $oper,Y
			case 0x61: do_adc(rhs_indx());   break; // ADC ($oper,X)
			case 0x71: do_adc(rhs_indy());   break; // ADC ($oper),Y

			// AND
			case 0x32: update_NZ(cpu6502.regA &= rhs_ind_zp()); break; // WDC65C02 AND ($zp)
			case 0x29: update_NZ(cpu6502.regA &= rhs_imm());    break; // AND #oper
			case 0x25: update_NZ(cpu6502.regA &= rhs_zp());     break; // AND $zp
			case 0x35: update_NZ(cpu6502.regA &= rhs_zpx());    break; // AND zp,X
			case 0x2D: update_NZ(cpu6502.regA &= rhs_abs());    break; // AND $oper
			case 0x3D: update_NZ(cpu6502.regA &= rhs_absx());   break; // AND $oper,X
			case 0x39: update_NZ(cpu6502.regA &= rhs_absy());   break; // AND $oper,Y
			case 0x21: update_NZ(cpu6502.regA &= rhs_indx());   break; // AND ($oper,X)
			case 0x31: update_NZ(cpu6502.regA &= rhs_indy());   break; // AND ($oper),Y

			// ASL
			case 0x0A: // ASL A
				res = (uint16_t)cpu6502.regA << 1;
				cpu6502.regA = res;
				update_NZC(res);
				cpu6502_count(2);
				break;
			case 0x06: do_asl_mem(addr_zp());      break; // ASL $zp
			case 0x16: do_asl_mem(addr_zpx());     break; // ASL zp,X
			case 0x0E: do_asl_mem(addr_abs());     break; // ASL $oper
			case 0x1E: do_asl_mem(addr_absx(0));   break; // ASL $oper,X

			// WDC65C02 BBR
			case 0x0F: case 0x1F: case 0x2F: case 0x3F:
			case 0x4F: case 0x5F: case 0x6F: case 0x7F:
				val1 = cache_read_byte(cache_read_byte(cpu6502.regPC++));
				addr = (uint16_t)(cache_read_byte(cpu6502.regPC++) ^ 0x80) - 0x80;
				if (!(val1 & (1 << (opcode >> 4)))) cpu6502.regPC += addr;
				cpu6502_count(5);
				break;

			// WDC65C02 BBS
			case 0x8F: case 0x9F: case 0xAF: case 0xBF:
			case 0xCF: case 0xDF: case 0xEF: case 0xFF:
				val1 = cache_read_byte(cache_read_byte(cpu6502.regPC++));
				addr = (uint16_t)(cache_read_byte(cpu6502.regPC++) ^ 0x80) - 0x80;
				if (val1 & (1 << ((opcode >> 4) - 8))) cpu6502.regPC += addr;
				cpu6502_count(5);
				break;

			// BIT
			case 0x24: do_bit(rhs_zp());   break; // BIT $zp
			case 0x2C: do_bit(rhs_abs());  break; // BIT $oper
			case 0x89: do_bit(rhs_imm());  break; // WDC65C02 BIT #oper
			case 0x3C: do_bit(rhs_absx()); break; // WDC65C02 BIT oper,X
			case 0x34: do_bit(rhs_zpx());  break; // WDC65C02 BIT zp,X

			// BRA (WDC65C02)
			case 0x80:
				addr = (uint16_t)(cache_read_byte(cpu6502.regPC++) ^ 0x80) - 0x80;
				cpu6502.regPC += addr;
				cpu6502_count(3);
				break;

			// BRK
			case 0x00:
				addr = cpu6502.regPC + 1;
				push_byte((addr >> 8) & 0xFF);
				push_byte(addr & 0xFF);
				push_byte(cpu6502.regSR | FLAGS_B | 0x20);
				cpu6502.regSR |= FLAGS_I;
				cpu6502.regPC = cache_read_word(0xFFFE);
				cpu6502_count(7);
				break;

			// Branches
			case 0x90: do_branch(!(cpu6502.regSR & FLAGS_C)); break; // BCC
			case 0xB0: do_branch( (cpu6502.regSR & FLAGS_C)); break; // BCS
			case 0xF0: do_branch( (cpu6502.regSR & FLAGS_Z)); break; // BEQ
			case 0x30: do_branch( (cpu6502.regSR & FLAGS_N)); break; // BMI
			case 0xD0: do_branch(!(cpu6502.regSR & FLAGS_Z)); break; // BNE
			case 0x10: do_branch(!(cpu6502.regSR & FLAGS_N)); break; // BPL
			case 0x50: do_branch(!(cpu6502.regSR & FLAGS_V)); break; // BVC
			case 0x70: do_branch( (cpu6502.regSR & FLAGS_V)); break; // BVS

			// Flag clears
			case 0x18: cpu6502.regSR &= ~FLAGS_C; cpu6502_count(2); break; // CLC
			case 0xD8: cpu6502.regSR &= ~FLAGS_D; cpu6502_count(2); break; // CLD
			case 0x58: cpu6502.regSR &= ~FLAGS_I; cpu6502_count(2); break; // CLI
			case 0xB8: cpu6502.regSR &= ~FLAGS_V; cpu6502_count(2); break; // CLV

			// CMP
			case 0xD2: update_cmp((uint16_t)cpu6502.regA - rhs_ind_zp()); break; // WDC65C02 CMP ($zp)
			case 0xC9: update_cmp((uint16_t)cpu6502.regA - rhs_imm());    break; // CMP #oper
			case 0xC5: update_cmp((uint16_t)cpu6502.regA - rhs_zp());     break; // CMP $zp
			case 0xD5: update_cmp((uint16_t)cpu6502.regA - rhs_zpx());    break; // CMP zp,X
			case 0xCD: update_cmp((uint16_t)cpu6502.regA - rhs_abs());    break; // CMP $oper
			case 0xDD: update_cmp((uint16_t)cpu6502.regA - rhs_absx());   break; // CMP $oper,X
			case 0xD9: update_cmp((uint16_t)cpu6502.regA - rhs_absy());   break; // CMP $oper,Y
			case 0xC1: update_cmp((uint16_t)cpu6502.regA - rhs_indx());   break; // CMP ($oper,X)
			case 0xD1: update_cmp((uint16_t)cpu6502.regA - rhs_indy());   break; // CMP ($oper),Y

			// CPX
			case 0xE0: update_cmp((uint16_t)cpu6502.regX - rhs_imm()); break; // CPX #oper
			case 0xE4: update_cmp((uint16_t)cpu6502.regX - rhs_zp());  break; // CPX $zp
			case 0xEC: update_cmp((uint16_t)cpu6502.regX - rhs_abs()); break; // CPX $oper

			// CPY
			case 0xC0: update_cmp((uint16_t)cpu6502.regY - rhs_imm()); break; // CPY #oper
			case 0xC4: update_cmp((uint16_t)cpu6502.regY - rhs_zp());  break; // CPY $zp
			case 0xCC: update_cmp((uint16_t)cpu6502.regY - rhs_abs()); break; // CPY $oper

			// DEC / DEX / DEY
			case 0x3A: update_NZ(--cpu6502.regA); cpu6502_count(2); break; // WDC65C02 DEC A
			case 0xC6: do_dec_mem(addr_zp());    break; // DEC $zp
			case 0xD6: do_dec_mem(addr_zpx());   break; // DEC $zp,X
			case 0xCE: do_dec_mem(addr_abs());   break; // DEC $oper
			case 0xDE: do_dec_mem(addr_absx(0)); break; // DEC $oper,X
			case 0xCA: update_NZ(--cpu6502.regX); cpu6502_count(2); break; // DEX
			case 0x88: update_NZ(--cpu6502.regY); cpu6502_count(2); break; // DEY

			// EOR
			case 0x52: update_NZ(cpu6502.regA ^= rhs_ind_zp()); break; // WDC65C02 EOR ($zp)
			case 0x49: update_NZ(cpu6502.regA ^= rhs_imm());    break; // EOR #oper
			case 0x45: update_NZ(cpu6502.regA ^= rhs_zp());     break; // EOR $zp
			case 0x55: update_NZ(cpu6502.regA ^= rhs_zpx());    break; // EOR zp,X
			case 0x4D: update_NZ(cpu6502.regA ^= rhs_abs());    break; // EOR $oper
			case 0x5D: update_NZ(cpu6502.regA ^= rhs_absx());   break; // EOR $oper,X
			case 0x59: update_NZ(cpu6502.regA ^= rhs_absy());   break; // EOR $oper,Y
			case 0x41: update_NZ(cpu6502.regA ^= rhs_indx());   break; // EOR ($oper,X)
			case 0x51: update_NZ(cpu6502.regA ^= rhs_indy());   break; // EOR ($oper),Y

			// INC / INX / INY
			case 0x1A: update_NZ(++cpu6502.regA); cpu6502_count(2); break; // WDC65C02 INC A
			case 0xE6: do_inc_mem(addr_zp());    break; // INC $zp
			case 0xF6: do_inc_mem(addr_zpx());   break; // INC $zp,X
			case 0xEE: do_inc_mem(addr_abs());   break; // INC $oper
			case 0xFE: do_inc_mem(addr_absx(0)); break; // INC $oper,X
			case 0xE8: update_NZ(++cpu6502.regX); cpu6502_count(2); break; // INX
			case 0xC8: update_NZ(++cpu6502.regY); cpu6502_count(2); break; // INY

			// JMP / JSR
			case 0x7C: // WDC65C02 JMP (abs,X)
				cpu6502.regPC = cache_read_word(cache_read_word(cpu6502.regPC) + cpu6502.regX);
				cpu6502_count(6);
				break;
			case 0x4C: // JMP $oper
				cpu6502.regPC = cache_read_word(cpu6502.regPC);
				cpu6502_count(3);
				break;
			case 0x6C: // JMP ($oper)
				addr = cache_read_word(cpu6502.regPC);
				if (0 && (addr & 0xFF) == 0xFF) {
					cpu6502.regPC = cache_read_byte(addr) | ((uint16_t)cache_read_byte(addr & 0xFF00) << 8);
				} else {
					cpu6502.regPC = cache_read_word(addr);
				}
				cpu6502_count(5);
				break;
			case 0x20: // JSR $oper
				addr = cpu6502.regPC + 1;
				push_byte((addr >> 8) & 0xFF);
				push_byte(addr & 0xFF);
				cpu6502.regPC = cache_read_word(cpu6502.regPC);
				cpu6502_count(6);
				break;

			// LDA
			case 0xB2: update_NZ(cpu6502.regA = rhs_ind_zp()); break; // WDC65C02 LDA ($zp)
			case 0xA9: update_NZ(cpu6502.regA = rhs_imm());    break; // LDA #oper
			case 0xA5: update_NZ(cpu6502.regA = rhs_zp());     break; // LDA $zp
			case 0xB5: update_NZ(cpu6502.regA = rhs_zpx());    break; // LDA zp,X
			case 0xAD: update_NZ(cpu6502.regA = rhs_abs());    break; // LDA $oper
			case 0xBD: update_NZ(cpu6502.regA = rhs_absx());   break; // LDA $oper,X
			case 0xB9: update_NZ(cpu6502.regA = rhs_absy());   break; // LDA $oper,Y
			case 0xA1: update_NZ(cpu6502.regA = rhs_indx());   break; // LDA ($oper,X)
			case 0xB1: update_NZ(cpu6502.regA = rhs_indy());   break; // LDA ($oper),Y

			// LDX
			case 0xA2: update_NZ(cpu6502.regX = rhs_imm());  break; // LDX #oper
			case 0xA6: update_NZ(cpu6502.regX = rhs_zp());   break; // LDX $zp
			case 0xB6: update_NZ(cpu6502.regX = rhs_zpy());  break; // LDX zp,Y
			case 0xAE: update_NZ(cpu6502.regX = rhs_abs());  break; // LDX $oper
			case 0xBE: update_NZ(cpu6502.regX = rhs_absy()); break; // LDX $oper,Y

			// LDY
			case 0xA0: update_NZ(cpu6502.regY = rhs_imm());  break; // LDY #oper
			case 0xA4: update_NZ(cpu6502.regY = rhs_zp());   break; // LDY $zp
			case 0xB4: update_NZ(cpu6502.regY = rhs_zpx());  break; // LDY zp,X
			case 0xAC: update_NZ(cpu6502.regY = rhs_abs());  break; // LDY $oper
			case 0xBC: update_NZ(cpu6502.regY = rhs_absx()); break; // LDY $oper,X

			// LSR
			case 0x4A: // LSR A
				res = cpu6502.regA;
				val1 = res >> 1;
				cpu6502.regA = val1;
				update_NZC(val1 | (((uint16_t)res << 8) & 0x100));
				cpu6502_count(2);
				break;
			case 0x46: do_lsr_mem(addr_zp());    break; // LSR $zp
			case 0x56: do_lsr_mem(addr_zpx());   break; // LSR zp,X
			case 0x4E: do_lsr_mem(addr_abs());   break; // LSR $oper
			case 0x5E: do_lsr_mem(addr_absx(0)); break; // LSR $oper,X

			// NOP
			case 0xEA: cpu6502_count(2); break;

			// ORA
			case 0x12: update_NZ(cpu6502.regA |= rhs_ind_zp()); break; // WDC65C02 ORA ($zp)
			case 0x09: update_NZ(cpu6502.regA |= rhs_imm());    break; // ORA #oper
			case 0x05: update_NZ(cpu6502.regA |= rhs_zp());     break; // ORA $zp
			case 0x15: update_NZ(cpu6502.regA |= rhs_zpx());    break; // ORA zp,X
			case 0x0D: update_NZ(cpu6502.regA |= rhs_abs());    break; // ORA $oper
			case 0x1D: update_NZ(cpu6502.regA |= rhs_absx());   break; // ORA $oper,X
			case 0x19: update_NZ(cpu6502.regA |= rhs_absy());   break; // ORA $oper,Y
			case 0x01: update_NZ(cpu6502.regA |= rhs_indx());   break; // ORA ($oper,X)
			case 0x11: update_NZ(cpu6502.regA |= rhs_indy());   break; // ORA ($oper),Y

			// Stack Push / Pull
			case 0x48: push_byte(cpu6502.regA); cpu6502_count(3); break; // PHA
			case 0x08: push_byte(cpu6502.regSR | FLAGS_B | 0x20); cpu6502_count(3); break; // PHP
			case 0xDA: push_byte(cpu6502.regX); cpu6502_count(3); break; // WDC65C02 PHX
			case 0x5A: push_byte(cpu6502.regY); cpu6502_count(3); break; // WDC65C02 PHY
			case 0x68: update_NZ(cpu6502.regA = pop_byte()); cpu6502_count(4); break; // PLA
			case 0xFA: update_NZ(cpu6502.regX = pop_byte()); cpu6502_count(4); break; // WDC65C02 PLX
			case 0x7A: update_NZ(cpu6502.regY = pop_byte()); cpu6502_count(4); break; // WDC65C02 PLY
			case 0x28: cpu6502.regSR = pop_byte() & ~(0x20 | FLAGS_B); cpu6502_count(4); break; // PLP

			// WDC65C02 RMB
			case 0x07: case 0x17: case 0x27: case 0x37:
			case 0x47: case 0x57: case 0x67: case 0x77:
				addr = addr_zp();
				cache_write_byte(addr, cache_read_byte(addr) & ~(1 << (opcode >> 4)));
				cpu6502_count(2);
				break;

			// ROL
			case 0x2A: // ROL A
				res = ((uint16_t)cpu6502.regA << 1) | (cpu6502.regSR & FLAGS_C);
				cpu6502.regA = res;
				update_NZC(res);
				cpu6502_count(2);
				break;
			case 0x26: do_rol_mem(addr_zp());    break; // ROL $zp
			case 0x36: do_rol_mem(addr_zpx());   break; // ROL zp,X
			case 0x2E: do_rol_mem(addr_abs());   break; // ROL $oper
			case 0x3E: do_rol_mem(addr_absx(0)); break; // ROL $oper,X

			// ROR
			case 0x6A: // ROR A
				res = cpu6502.regA;
				val1 = (res >> 1) | (((uint16_t)cpu6502.regSR & FLAGS_C) << 7);
				cpu6502.regA = val1;
				update_NZC(val1 | ((res & 1) << 8));
				cpu6502_count(2);
				break;
			case 0x66: do_ror_mem(addr_zp());    break; // ROR $zp
			case 0x76: do_ror_mem(addr_zpx());   break; // ROR zp,X
			case 0x6E: do_ror_mem(addr_abs());   break; // ROR $oper
			case 0x7E: do_ror_mem(addr_absx(0)); break; // ROR $oper,X

			// RTI / RTS
			case 0x40: // RTI
				cpu6502.regSR = pop_byte() & ~(0x20 | FLAGS_B);
				res = pop_byte();
				res |= (uint16_t)pop_byte() << 8;
				cpu6502.regPC = res;
				cpu6502_count(6);
				break;
			case 0x60: // RTS
				res = pop_byte();
				res |= (uint16_t)pop_byte() << 8;
				cpu6502.regPC = res + 1;
				cpu6502_count(6);
				break;

			// SBC
			case 0xF2: do_sbc(rhs_ind_zp()); break; // WDC65C02 SBC ($zp)
			case 0xE9: do_sbc(rhs_imm());    break; // SBC #oper
			case 0xE5: do_sbc(rhs_zp());     break; // SBC $zp
			case 0xF5: do_sbc(rhs_zpx());    break; // SBC zp,X
			case 0xED: do_sbc(rhs_abs());    break; // SBC $oper
			case 0xFD: do_sbc(rhs_absx());   break; // SBC $oper,X
			case 0xF9: do_sbc(rhs_absy());   break; // SBC $oper,Y
			case 0xE1: do_sbc(rhs_indx());   break; // SBC ($oper,X)
			case 0xF1: do_sbc(rhs_indy());   break; // SBC ($oper),Y

			// Flag sets
			case 0x38: cpu6502.regSR |= FLAGS_C; cpu6502_count(2); break; // SEC
			case 0xF8: cpu6502.regSR |= FLAGS_D; cpu6502_count(2); break; // SED
			case 0x78: cpu6502.regSR |= FLAGS_I; cpu6502_count(2); break; // SEI

			// WDC65C02 SMB
			case 0x87: case 0x97: case 0xA7: case 0xB7:
			case 0xC7: case 0xD7: case 0xE7: case 0xF7:
				addr = addr_zp();
				cache_write_byte(addr, cache_read_byte(addr) | (1 << ((opcode >> 4) - 8)));
				cpu6502_count(2);
				break;

			// STA
			case 0x92: cache_write_byte(addr_ind_zp(), cpu6502.regA); break; // WDC65C02 STA ($zp)
			case 0x85: cache_write_byte(addr_zp(),     cpu6502.regA); break; // STA $zp
			case 0x95: cache_write_byte(addr_zpx(),    cpu6502.regA); break; // STA zp,X
			case 0x8D: cache_write_byte(addr_abs(),    cpu6502.regA); break; // STA $oper
			case 0x9D: cache_write_byte(addr_absx(0),  cpu6502.regA); break; // STA $oper,X
			case 0x99: cache_write_byte(addr_absy(0),  cpu6502.regA); break; // STA $oper,Y
			case 0x81: cache_write_byte(addr_indx(),   cpu6502.regA); break; // STA ($oper,X)
			case 0x91: cache_write_byte(addr_indy(0),  cpu6502.regA); break; // STA ($oper),Y

			// STX
			case 0x86: cache_write_byte(addr_zp(),  cpu6502.regX); break; // STX $zp
			case 0x96: cache_write_byte(addr_zpy(), cpu6502.regX); break; // STX $zp,Y
			case 0x8E: cache_write_byte(addr_abs(), cpu6502.regX); break; // STX $oper

			// STY
			case 0x84: cache_write_byte(addr_zp(),  cpu6502.regY); break; // STY $zp
			case 0x94: cache_write_byte(addr_zpx(), cpu6502.regY); break; // STY $zp,X
			case 0x8C: cache_write_byte(addr_abs(), cpu6502.regY); break; // STY $oper

			// STZ (WDC65C02)
			case 0x64: cache_write_byte(addr_zp(),    0); break; // STZ zp
			case 0x74: cache_write_byte(addr_zpx(),   0); break; // STZ zp,X
			case 0x9C: cache_write_byte(addr_abs(),   0); break; // STZ abs
			case 0x9E: cache_write_byte(addr_absx(0), 0); break; // STZ abs,X

			// Transfers
			case 0xAA: update_NZ(cpu6502.regX = cpu6502.regA); cpu6502_count(2); break; // TAX
			case 0xA8: update_NZ(cpu6502.regY = cpu6502.regA); cpu6502_count(2); break; // TAY
			case 0xBA: update_NZ(cpu6502.regX = cpu6502.regSP); cpu6502_count(2); break; // TSX
			case 0x8A: update_NZ(cpu6502.regA = cpu6502.regX); cpu6502_count(2); break; // TXA
			case 0x9A: cpu6502.regSP = cpu6502.regX; cpu6502_count(2); break; // TXS
			case 0x98: update_NZ(cpu6502.regA = cpu6502.regY); cpu6502_count(2); break; // TYA

			// TRB / TSB (WDC65C02)
			case 0x1C: do_trb_mem(addr_abs()); break; // TRB abs
			case 0x14: do_trb_mem(addr_zp());  break; // TRB zp
			case 0x0C: do_tsb_mem(addr_abs()); break; // TSB abs
			case 0x04: do_tsb_mem(addr_zp());  break; // TSB zp
		}
	}
}

#endif

#endif
#undef LOG