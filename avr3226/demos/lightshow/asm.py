from __future__ import annotations

from dataclasses import dataclass
from typing import Dict, Iterable, List, Optional, Tuple, Union

LEDS = 300
SEQ_MAX = 2048
SEQ_REGS = 8

# Jump condition codes
SEQ_JCC_JMP = 0x00
SEQ_JCC_JNZ = 0x01
SEQ_JCC_JZ = 0x02

# Opcodes
SEQ_CMD_BLAST = 0x00
SEQ_CMD_ROTATE = 0x01
SEQ_CMD_SHIFT = 0x02
SEQ_CMD_REG_LDI = 0x03
SEQ_CMD_REG_ADD = 0x04
SEQ_CMD_REG_SUB = 0x05
SEQ_CMD_REG_MUL = 0x06
SEQ_CMD_REG_SHR = 0x07
SEQ_CMD_REG_AND = 0x08
SEQ_CMD_REG_OR = 0x09
SEQ_CMD_REG_XOR = 0x0A
SEQ_CMD_REG_NOT = 0x0B
SEQ_CMD_REG_JCC = 0x0C
SEQ_CMD_REG_LF = 0x0D
SEQ_CMD_REG_LD_F = 0x0E
SEQ_CMD_REG_ST_F = 0x0F
SEQ_CMD_QUANT = 0x10
SEQ_CMD_CALL = 0x11
SEQ_CMD_RET = 0x12
SEQ_CMD_DELAY = 0x13
SEQ_CMD_REG_PUSH = 0x14
SEQ_CMD_REG_POP = 0x15
SEQ_CMD_REG_MOV = 0x16
SEQ_CMD_REG_DIV = 0x17
SEQ_CMD_REG_MOD = 0x18
SEQ_CMD_ALLOC_S = 0x19
SEQ_CMD_REG_LD_S = 0x1A
SEQ_CMD_REG_ST_S = 0x1B

Target = Union[int, str]


@dataclass
class _Fixup:
    inst_index: int
    target: str


class SeqFunction:
    """Builds a sequence of 4-byte VM instructions with scoped labels."""

    def __init__(self, name: str, base_addr: int = 0) -> None:
        if not name:
            raise ValueError("Function name must be non-empty")
        self.name = name
        self.base_addr = base_addr
        self._words: List[int] = []
        self._labels: Dict[str, int] = {}
        self._fixups: List[_Fixup] = []

        # Entry point label for the function itself
        self._labels[self.name] = 0

    def scoped_label(self, local_name: str) -> str:
        """Return '<func_name>_<local_name>', or keep if already prefixed."""
        prefix = f"{self.name}_"
        if local_name == self.name or local_name.startswith(prefix):
            return local_name
        return f"{prefix}{local_name}"

    def label(self, local_name: str) -> str:
        """Define a label at the current instruction position."""
        full = self.scoped_label(local_name)
        if full in self._labels and self._labels[full] != len(self._words):
            raise ValueError(f"Duplicate label '{full}'")
        self._labels[full] = len(self._words)
        return full

    def __len__(self) -> int:
        return len(self._words)

    def _emit(self, cmd: int, arg1: int = 0, arg2: int = 0, arg3: int = 0) -> int:
        word = (
            ((cmd & 0xFF) << 24)
            | ((arg1 & 0xFF) << 16)
            | ((arg2 & 0xFF) << 8)
            | (arg3 & 0xFF)
        )
        idx = len(self._words)
        self._words.append(word)
        return idx

    @staticmethod
    def _check_reg(reg: int) -> int:
        if not (0 <= reg < SEQ_REGS):
            raise ValueError(f"Register out of range [0..{SEQ_REGS - 1}]: {reg}")
        return reg

    @staticmethod
    def _check_buf(buf: int) -> int:
        if buf not in (0, 1):
            raise ValueError(f"Frame buffer must be 0 or 1: {buf}")
        return buf

    @staticmethod
    def _cap_dist(dist: int) -> Tuple[int, int]:
        # arg1 bit 1 is bit 8 of distance; arg2 is bits [7:0]; capped at LEDS
        d = min(max(0, dist), LEDS)
        hi_bit = ((d >> 8) & 1) << 1
        lo_byte = d & 0xFF
        return hi_bit, lo_byte

    def _alu_op(
        self,
        cmd: int,
        dst: int,
        *,
        src_reg: Optional[int] = None,
        imm: Optional[int] = None,
    ) -> int:
        dst = self._check_reg(dst)
        if (src_reg is None) == (imm is None):
            raise ValueError("Specify either src_reg or imm (not both, not neither)")
        if imm is not None:
            val = imm & 0xFFFF
            arg1 = 0x80 | dst
            return self._emit(cmd, arg1, (val >> 8) & 0xFF, val & 0xFF)
        assert src_reg is not None
        src_reg = self._check_reg(src_reg)
        arg1 = ((src_reg & 0x7) << 3) | dst
        return self._emit(cmd, arg1, 0, 0)

    def _add_jump_or_call(
        self,
        cmd: int,
        target: Target,
        *,
        jcc: int = SEQ_JCC_JMP,
        reg: int = 0,
    ) -> int:
        if isinstance(target, int):
            addr = target & (SEQ_MAX - 1)
            arg1 = (((jcc & 0x7) << 3) | (self._check_reg(reg) & 0x7)) if cmd == SEQ_CMD_REG_JCC else 0
            return self._emit(cmd, arg1, (addr >> 8) & 0xFF, addr & 0xFF)

        full_target = self.scoped_label(target)
        arg1 = (((jcc & 0x7) << 3) | (self._check_reg(reg) & 0x7)) if cmd == SEQ_CMD_REG_JCC else 0
        idx = self._emit(cmd, arg1, 0, 0)
        self._fixups.append(_Fixup(inst_index=idx, target=full_target))
        return idx

    # --- Frame & LED Opcodes ---

    def blast(self, buf: int, load: bool = False, frame: int = 0) -> int:
        """SEQ_CMD_BLAST (0x00): output frame buffer; optionally load EEPROM frame first."""
        buf = self._check_buf(buf)
        arg1 = (2 if load else 0) | buf
        fr = frame & 0xFFFF
        return self._emit(SEQ_CMD_BLAST, arg1, (fr >> 8) & 0xFF, fr & 0xFF)

    def rotate(self, buf: int, dist: int) -> int:
        """SEQ_CMD_ROTATE (0x01): rotate frame buffer by dist (capped at LEDS)."""
        buf = self._check_buf(buf)
        hi_bit, lo_byte = self._cap_dist(dist)
        return self._emit(SEQ_CMD_ROTATE, hi_bit | buf, lo_byte, 0)

    def shift(self, buf: int, dist: int) -> int:
        """SEQ_CMD_SHIFT (0x02): shift frame buffer left by dist (capped at LEDS), zero-filling tail."""
        buf = self._check_buf(buf)
        hi_bit, lo_byte = self._cap_dist(dist)
        return self._emit(SEQ_CMD_SHIFT, hi_bit | buf, lo_byte, 0)

    def quant(self, src_buf: int) -> int:
        """SEQ_CMD_QUANT (0x10): shift bytes in src_buf right by 6 into src_buf ^ 1."""
        src_buf = self._check_buf(src_buf)
        return self._emit(SEQ_CMD_QUANT, src_buf, 0, 0)

    # --- Register & ALU Opcodes ---

    def ldi(self, reg: int, val: int) -> int:
        """SEQ_CMD_REG_LDI (0x03): load 16-bit immediate into reg."""
        reg = self._check_reg(reg)
        v = val & 0xFFFF
        return self._emit(SEQ_CMD_REG_LDI, reg, (v >> 8) & 0xFF, v & 0xFF)

    def add(self, dst: int, *, src_reg: Optional[int] = None, imm: Optional[int] = None) -> int:
        """SEQ_CMD_REG_ADD (0x04): dst += src_reg | imm."""
        return self._alu_op(SEQ_CMD_REG_ADD, dst, src_reg=src_reg, imm=imm)

    def sub(self, dst: int, *, src_reg: Optional[int] = None, imm: Optional[int] = None) -> int:
        """SEQ_CMD_REG_SUB (0x05): dst -= src_reg | imm."""
        return self._alu_op(SEQ_CMD_REG_SUB, dst, src_reg=src_reg, imm=imm)

    def mul(self, dst: int, *, src_reg: Optional[int] = None, imm: Optional[int] = None) -> int:
        """SEQ_CMD_REG_MUL (0x06): dst *= src_reg | imm."""
        return self._alu_op(SEQ_CMD_REG_MUL, dst, src_reg=src_reg, imm=imm)

    def shr(self, dst: int, *, src_reg: Optional[int] = None, imm: Optional[int] = None) -> int:
        """SEQ_CMD_REG_SHR (0x07): dst >>= (src_reg & 15) | imm."""
        return self._alu_op(SEQ_CMD_REG_SHR, dst, src_reg=src_reg, imm=imm)

    def and_(self, dst: int, *, src_reg: Optional[int] = None, imm: Optional[int] = None) -> int:
        """SEQ_CMD_REG_AND (0x08): dst &= src_reg | imm."""
        return self._alu_op(SEQ_CMD_REG_AND, dst, src_reg=src_reg, imm=imm)

    def or_(self, dst: int, *, src_reg: Optional[int] = None, imm: Optional[int] = None) -> int:
        """SEQ_CMD_REG_OR (0x09): dst |= src_reg | imm."""
        return self._alu_op(SEQ_CMD_REG_OR, dst, src_reg=src_reg, imm=imm)

    def xor(self, dst: int, *, src_reg: Optional[int] = None, imm: Optional[int] = None) -> int:
        """SEQ_CMD_REG_XOR (0x0A): dst ^= src_reg | imm."""
        return self._alu_op(SEQ_CMD_REG_XOR, dst, src_reg=src_reg, imm=imm)

    def not_(self, dst: int, src_reg: int) -> int:
        """SEQ_CMD_REG_NOT (0x0B): dst = !reg[src_reg] (logical/boolean negation in firmware)."""
        dst = self._check_reg(dst)
        src_reg = self._check_reg(src_reg)
        arg1 = ((src_reg & 0x7) << 3) | dst
        return self._emit(SEQ_CMD_REG_NOT, arg1, 0, 0)

    # --- Memory / Frame Access Opcodes ---

    def load_frame_reg(self, buf: int, idx_reg: int) -> int:
        """SEQ_CMD_REG_LF (0x0D): load EEPROM frame (reg[idx_reg] & 0x7F) into buf."""
        buf = self._check_buf(buf)
        idx_reg = self._check_reg(idx_reg)
        arg1 = ((buf & 1) << 3) | idx_reg
        return self._emit(SEQ_CMD_REG_LF, arg1, 0, 0)

    @staticmethod
    def _split_imm16(addr: int) -> tuple[int, int]:
        if not isinstance(addr, int) or isinstance(addr, bool) or not (0 <= addr <= 0xFFFF):
            raise ValueError(f"Immediate address out of uint16 range: {addr!r}")
        return (addr >> 8) & 0xFF, addr & 0xFF

    def ld_f(
        self,
        dst_reg: int,
        buf: int,
        offset_reg: int | None = None,
        *,
        addr: int | None = None,
    ) -> int:
        """SEQ_CMD_REG_LD_F (0x0E): dst_reg = led_data[buf][min(eff_addr, LEDS*3 - 1)]."""
        dst_reg = self._check_reg(dst_reg)
        buf = self._check_buf(buf)

        if addr is not None and offset_reg is not None:
            raise ValueError("Specify either offset_reg or addr, not both")
        if addr is None and offset_reg is None:
            raise ValueError("Must specify either offset_reg or addr")

        base_arg1 = ((dst_reg & 0x7) << 4) | ((buf & 1) << 3)
        if addr is not None:
            arg2, arg3 = self._split_imm16(addr)
            return self._emit(SEQ_CMD_REG_LD_F, 0x80 | base_arg1, arg2, arg3)

        reg_idx = self._check_reg(offset_reg)
        return self._emit(SEQ_CMD_REG_LD_F, base_arg1 | (reg_idx & 0x7), 0, 0)

    def st_f(
        self,
        buf: int,
        offset_reg: int | None,
        src_reg: int,
        *,
        addr: int | None = None,
    ) -> int:
        """SEQ_CMD_REG_ST_F (0x0F): led_data[buf][min(eff_addr, LEDS*3 - 1)] = reg[src_reg]."""
        src_reg = self._check_reg(src_reg)
        buf = self._check_buf(buf)

        if addr is not None and offset_reg is not None:
            raise ValueError("Specify either offset_reg or addr, not both")
        if addr is None and offset_reg is None:
            raise ValueError("Must specify either offset_reg or addr")

        base_arg1 = ((src_reg & 0x7) << 4) | ((buf & 1) << 3)
        if addr is not None:
            arg2, arg3 = self._split_imm16(addr)
            return self._emit(SEQ_CMD_REG_ST_F, 0x80 | base_arg1, arg2, arg3)

        reg_idx = self._check_reg(offset_reg)
        return self._emit(SEQ_CMD_REG_ST_F, base_arg1 | (reg_idx & 0x7), 0, 0)

    # --- Control Flow & Timing Opcodes ---

    def jmp(self, target: Target) -> int:
        """SEQ_CMD_REG_JCC (0x0C, SEQ_JCC_JMP): unconditional jump to target."""
        return self._add_jump_or_call(SEQ_CMD_REG_JCC, target, jcc=SEQ_JCC_JMP, reg=0)

    def jnz(self, reg: int, target: Target) -> int:
        """SEQ_CMD_REG_JCC (0x0C, SEQ_JCC_JNZ): jump to target if reg != 0."""
        return self._add_jump_or_call(SEQ_CMD_REG_JCC, target, jcc=SEQ_JCC_JNZ, reg=reg)

    def jz(self, reg: int, target: Target) -> int:
        """SEQ_CMD_REG_JCC (0x0C, SEQ_JCC_JZ): jump to target if reg == 0."""
        return self._add_jump_or_call(SEQ_CMD_REG_JCC, target, jcc=SEQ_JCC_JZ, reg=reg)

    def call(self, target: Target) -> int:
        """SEQ_CMD_CALL (0x11): call subroutine at target."""
        return self._add_jump_or_call(SEQ_CMD_CALL, target)

    def ret(self) -> int:
        """SEQ_CMD_RET (0x12): return from subroutine."""
        return self._emit(SEQ_CMD_RET, 0, 0, 0)

    def delay_10ms(self, units: int) -> int:
        """SEQ_CMD_DELAY (0x13): delay (units & 0xFF) * 10 ms."""
        return self._emit(SEQ_CMD_DELAY, 0, 0, units & 0xFF)

    def push(self, reg: int) -> int:
        """SEQ_CMD_REG_PUSH (0x14): push 16-bit reg[reg & 7] onto VM stack."""
        reg = self._check_reg(reg)
        return self._emit(SEQ_CMD_REG_PUSH, reg & 0x7, 0, 0)

    def pop(self, reg: int) -> int:
        """SEQ_CMD_REG_POP (0x15): pop 16-bit value from VM stack into reg[reg & 7]."""
        reg = self._check_reg(reg)
        return self._emit(SEQ_CMD_REG_POP, reg & 0x7, 0, 0)

    def mov(self, dst_reg: int, src_reg: int) -> int:
        """SEQ_CMD_REG_MOV (0x16): reg[dst_reg & 7] = reg[src_reg & 7]."""
        dst_reg = self._check_reg(dst_reg)
        src_reg = self._check_reg(src_reg)
        arg1 = ((src_reg & 0x7) << 3) | (dst_reg & 0x7)
        return self._emit(SEQ_CMD_REG_MOV, arg1, 0, 0)

    def div(
        self,
        dst_reg: int,
        src_reg: int | None = None,
        *,
        imm: int | None = None,
    ) -> int:
        """SEQ_CMD_REG_DIV: reg[dst] /= src_reg or uint16 imm."""
        dst_reg = self._check_reg(dst_reg)
        if imm is not None and src_reg is not None:
            raise ValueError("Specify either src_reg or imm, not both")
        if imm is None and src_reg is None:
            raise ValueError("Must specify either src_reg or imm")

        if imm is not None:
            if not isinstance(imm, int) or isinstance(imm, bool) or not (0 <= imm <= 0xFFFF):
                raise ValueError(f"Immediate out of uint16 range: {imm!r}")
            arg1 = 0x80 | (dst_reg & 0x7)
            return self._emit(SEQ_CMD_REG_DIV, arg1, (imm >> 8) & 0xFF, imm & 0xFF)

        src_idx = self._check_reg(src_reg)
        arg1 = ((src_idx & 0x7) << 3) | (dst_reg & 0x7)
        return self._emit(SEQ_CMD_REG_DIV, arg1, 0, 0)

    def mod(
        self,
        dst_reg: int,
        src_reg: int | None = None,
        *,
        imm: int | None = None,
    ) -> int:
        """SEQ_CMD_REG_MOD: reg[dst] %= src_reg or uint16 imm."""
        dst_reg = self._check_reg(dst_reg)
        if imm is not None and src_reg is not None:
            raise ValueError("Specify either src_reg or imm, not both")
        if imm is None and src_reg is None:
            raise ValueError("Must specify either src_reg or imm")

        if imm is not None:
            if not isinstance(imm, int) or isinstance(imm, bool) or not (0 <= imm <= 0xFFFF):
                raise ValueError(f"Immediate out of uint16 range: {imm!r}")
            arg1 = 0x80 | (dst_reg & 0x7)
            return self._emit(SEQ_CMD_REG_MOD, arg1, (imm >> 8) & 0xFF, imm & 0xFF)

        src_idx = self._check_reg(src_reg)
        arg1 = ((src_idx & 0x7) << 3) | (dst_reg & 0x7)
        return self._emit(SEQ_CMD_REG_MOD, arg1, 0, 0)

    @staticmethod
    def _check_u8(val: int, name: str) -> int:
        if not isinstance(val, int) or isinstance(val, bool) or not (0 <= val <= 0xFF):
            raise ValueError(f"{name} out of uint8 range (0..255): {val!r}")
        return val

    def alloc_s(self, count: int) -> int:
        """SEQ_CMD_ALLOC_S (arg1[0] = 1): allocate `count` (0..255) entries on VM stack."""
        count = self._check_u8(count, "count")
        return self._emit(SEQ_CMD_ALLOC_S, 1, count, 0)

    def free_s(self, count: int) -> int:
        """SEQ_CMD_ALLOC_S (arg1[0] = 0): free `count` (0..255) entries from VM stack."""
        count = self._check_u8(count, "count")
        return self._emit(SEQ_CMD_ALLOC_S, 0, count, 0)

    def ld_s(self, dst_reg: int, depth: int) -> int:
        """SEQ_CMD_REG_LD_S: reg[dst_reg & 7] = stack[sp - depth] (1 = top of stack)."""
        dst_reg = self._check_reg(dst_reg)
        depth = self._check_u8(depth, "depth")
        if depth == 0:
            raise ValueError("depth=0 would read seq_stack[seq_sp] above top of stack")
        return self._emit(SEQ_CMD_REG_LD_S, dst_reg & 0x7, depth, 0)

    def st_s(self, depth: int, src_reg: int) -> int:
        """SEQ_CMD_REG_ST_S: stack[sp - depth] = reg[src_reg & 7] (1 = top of stack)."""
        src_reg = self._check_reg(src_reg)
        depth = self._check_u8(depth, "depth")
        if depth == 0:
            raise ValueError("depth=0 would write seq_stack[seq_sp] above top of stack")
        return self._emit(SEQ_CMD_REG_ST_S, src_reg & 0x7, depth, 0)


    # --- Linking & Emission ---
    def resolve(
        self,
        base_addr: Optional[int] = None,
        global_labels: Optional[Dict[str, int]] = None,
    ) -> List[int]:
        """Resolve all label fixups and return list of 32-bit words."""
        start = self.base_addr if base_addr is None else base_addr
        symbol_table: Dict[str, int] = {
            name: start + offset for name, offset in self._labels.items()
        }
        if global_labels:
            symbol_table.update(global_labels)

        out = list(self._words)
        for fixup in self._fixups:
            key = fixup.target if fixup.target in symbol_table else fixup.target.removeprefix(f"{self.name}_")
            if key not in symbol_table:
                raise KeyError(f"Unresolved label '{fixup.target}' in function '{self.name}'")
            addr = symbol_table[key] & (SEQ_MAX - 1)
            word = out[fixup.inst_index]
            out[fixup.inst_index] = (word & 0xFFFF0000) | addr
        return out


def link_functions(funcs: Iterable[SeqFunction], start_addr: int = 0) -> Tuple[List[int], Dict[str, int]]:
    """Concatenate SeqFunction instances sequentially and resolve cross-function labels."""
    func_list = list(funcs)
    global_labels: Dict[str, int] = {}
    cursor = start_addr

    for fn in func_list:
        for local_label, offset in fn._labels.items():
            full_label = fn.scoped_label(local_label)
            if full_label in global_labels:
                raise ValueError(f"Duplicate global label '{full_label}'")
            global_labels[full_label] = cursor + offset
        cursor += len(fn)

    if cursor > SEQ_MAX:
        raise ValueError(f"Total sequence length ({cursor}) exceeds SEQ_MAX ({SEQ_MAX})")

    program: List[int] = []
    cursor = start_addr
    for fn in func_list:
        program.extend(fn.resolve(base_addr=cursor, global_labels=global_labels))
        cursor += len(fn)

    return program, global_labels

from pathlib import Path
from typing import Iterable, Union

def write_hex_file(
    path: Union[str, Path],
    words: Iterable[int],
    total_lines: int = SEQ_MAX,
    pad_value: int = 0x00000000,
) -> None:
    """Write 32-bit sequence words to a text file with exact `total_lines` lines of 8-hex digits."""
    word_list = [w & 0xFFFFFFFF for w in words]
    if len(word_list) > total_lines:
        raise ValueError(
            f"Sequence length ({len(word_list)}) exceeds total_lines ({total_lines})"
        )

    pad = pad_value & 0xFFFFFFFF
    padded = word_list + [pad] * (total_lines - len(word_list))

    out_path = Path(path)
    with out_path.open("w", encoding="utf-8", newline="\n") as f:
        for word in padded:
            f.write(f"{word:08x}\n")

# demo loop that keeps "ledkeep" LEDs activated out of the LEDS total
def prog_ledkeep(ledkeep: int) -> SeqFunction:
    # construct a demo which:
    # 1. loads frame 1 into buffer 0
    # 2. rotates buffer 0 by 1
    # 3. Copies ledkeep LEDs from buffer 0 to buffer 1
    # 4. Zeroes the remaining LEDs in buffer 1
    # 5. Blasts out buffer 1
    # 6. Delays 500 ms
    # 7. jumps to step 2

    app = SeqFunction("main")
    # demo that loads a frame and truncates the string (if you don't want the full LED string showing)
    app.blast(0, 1, 0)

    # zero the entire second buffer
    app.ldi(0, 0)             #r0 = 0
    app.ldi(1, LEDS * 3)      #r1 = LED bytes
    app.ldi(2, 0)             #r2 = 0
    app.label("zerobuf")
    app.st_f(buf=1, offset_reg=0, src_reg=2) # led_data[1][r0] = r2
    app.add(0, imm=1)         #r0 = r0 + 1
    app.sub(1, imm=1)         #r1 = r1 - 1
    app.jnz(1, "zerobuf")     #jnz r1, zerobuff
    
    # demo loop starts here
    app.label("demotop")      #demotop
    app.rotate(0, 1)          #rotate string by 1
    app.ldi(0, 0)             # r0 = 0
    app.ldi(1, 3*ledkeep)     # r1 = 3*ledkeep, number of LEDS to keep
    # loop
    app.label("topcopy")
    # load 
    app.ld_f(dst_reg=2, buf=0, offset_reg=0) # r2 == led_data[0][r0]
    app.st_f(buf=1, offset_reg=0, src_reg=2) # led_data[1][r0] = r2
    app.add(0, imm=1)        # r0 = r0 + 1
    app.sub(1, imm=1)        # r1 = r1 - 1
    app.jnz(1, "topcopy")    # jnz r1, topcopy
    app.blast(buf=1, load=0, frame=0)
    app.delay_10ms(50)
    app.jmp("demotop")
    return app

# routine to compute the LED offset (NOT BYTE!!!) for an X * Y strip using columns Y tall that zig tag
# column 0 goes down (increasing Y), column 1 goes up (decreasing Y), etc.
# r0=x, r1=y ===> r2 == offset
def prog_gridtooff(Y: int) -> SeqFunction:
    app = SeqFunction("gridtooff")

    # basically we're doing r0 * Y + (r0&1 ? Y - y - 1 : y)
    app.mov(dst_reg=2, src_reg=0)                   # r2 = r0
    app.and_(dst=2, imm=1)                          # r2 = r2 & 1
    app.jnz(reg=2, target="gridrev")                # jnz r2,gridrev 
    # x is even so r2 = y
    app.mov(dst_reg=2, src_reg=1)                   # r2 = r1
    app.jmp(target="addx")                          # jmp addx
    # x is odd so r2 = Y - y - 1
    app.label("gridrev")
    app.ldi(reg=2, val=Y)                           # r2 = Y
    app.sub(dst=2, src_reg=1)                       # r2 = Y - y
    app.sub(dst=2, imm=1)                           # r2 = Y - y - 1
    # now add x*Y
    app.label("addx")
    app.push(reg=3)                                 # push r3
    app.mov(dst_reg=3,src_reg=0)                    # r3 = r0
    app.mul(dst=3, imm=Y)                           # r3 = r0 * Y
    app.add(dst=2, src_reg=3)                       # r2 = r2 + r3
    app.pop(reg=3)                                  # pop r3
    # done
    app.ret()                                       # ret
    return app

# plot a 222 starting at a given LED offset
# r2 = LED offset, r3 == RGB222
def prog_plot222() -> SeqFunction:
    app = SeqFunction("plot222")

    # save the colour and offset
    app.push(reg=2)                                 # push r2
    app.push(reg=3)                                 # push r3

    # multiply r2 by 3 initially to get byte offset
    app.mul(dst=2, imm=3)                           # r2 = r2 * 3

    # strip out G value from RGB
    app.shr(dst=3, imm=2)                           # r3 = r3 >> 2
    app.and_(dst=3, imm=3)                          # r3 = r3 & 3
    app.mul(dst=3, imm=8)                           # r3 = r3 * 8 (scale to out of 32)
    app.st_f(buf=1, offset_reg=2, src_reg=3)        # led_data[1][r2] = r3
    app.add(dst=2, imm=1)                           # r2 = r2 + 1
    app.ld_s(dst_reg=3, depth=1)                    # r3 = STACK[SP-1] ( the last pushed value which is the colour )

    # strip out R value from RGB
    app.shr(dst=3, imm=4)                           # r3 = r3 >> 4
    app.and_(dst=3, imm=3)                          # r3 = r3 & 3
    app.mul(dst=3, imm=8)                           # r3 = r3 * 8 (scale to out of 32)
    app.st_f(buf=1, offset_reg=2, src_reg=3)        # led_data[1][r2] = r3
    app.add(dst=2, imm=1)                           # r2 = r2 + 1
    app.ld_s(dst_reg=3, depth=1)                    # r3 = STACK[SP-1] ( the last pushed value which is the colour )

    # strip out B value from RGB
    app.and_(dst=3, imm=3)                          # r3 = r3 & 3
    app.mul(dst=3, imm=8)                           # r3 = r3 * 8 (scale to out of 32)
    app.st_f(buf=1, offset_reg=2, src_reg=3)        # led_data[1][r2] = r3
    app.add(dst=2, imm=1)                           # r2 = r2 + 1

    # restore regs
    app.pop(reg=3)                                  # pop r3
    app.pop(reg=2)                                  # pop r2
    app.ret()
    return app

if __name__ == "__main__":
    #app = prog_ledkeep(220)

    main = SeqFunction("main")

    main.ldi(reg=0, val=0)                          # r0 = 0
    main.ldi(reg=1, val=0)                          # r1 = 0
    main.label("top")

    # increment y and reduce mod 16
    main.add(dst=1, imm=1)                          # r1 = r1 + 1
    main.and_(dst=1, imm=15)                        # r1 = r1 & 15
    main.jnz(reg=1,target="drawpixel")              # jnz r1, drawpixel

    # y == 0 so increment x mod 16
    main.add(dst=0, imm=1)                          # r0 = r0 + 1
    main.and_(dst=0, imm=15)                        # r0 = r0 & 15

    # plot to yellow to (r0,r1)
    main.label("drawpixel")
    main.call("gridtooff")                          # call gridtooff, now r2 = LED offset
    main.ldi(reg=3, val=60)                         # r3 = 60 (yellow)
    main.call("plot222")
    main.blast(buf=1, load=False, frame=0)          # blast out buffer 1

    # now plot black to it to erase it
    main.ldi(reg=3, val=0)                          # r3 = 0 (black)
    main.call("plot222")
    main.jmp(target="top")                          # jmp top

    grid_app    = prog_gridtooff(16)
    plot222_app = prog_plot222()
    program, symbols = link_functions([main, grid_app, plot222_app])
    print(f"Program is {len(program)} of 2048 opcodes ({len(program)*100.0/2048.0} %) long.\n")
    write_hex_file("sequence_2048.hex", program)
