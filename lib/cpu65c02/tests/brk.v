task test_brk_opcode;
begin
// **** BRK opcode ($00) ****
    // BRK pushes PC+2, pushes SR with B & bit5 set, sets I, jumps to ($FFFE)
    $display("BRK, pushing PC+2 ($1236) and SR with B set, jumping to $4567...");
    clear_mem();
    // Vector at $FFFE/$FFFF -> $4567
    mem[16'hFFFE] = 8'h67;
    mem[16'hFFFF] = 8'h45;

    // Place BRK at $1234, padding byte at $1235, next-after-skip at $1236
    test_setup_opcode(8'h00, 8'hEA, 8'hEA);
    check_state(
        7,            // adjust if your BRK sequence uses 6 or 8 cycles
        8'hA5,        // test_A
        8'h11,        // test_X
        8'h22,        // test_Y
        8'hFF,        // test_SP
        8'b0000_0001, // test_SR (C=1, I=0, D=0)
        16'h4567,     // exp_pc (vector target)
        8'hFC,        // exp_sp (pushed PCH, PCL, SR -> FF - 3 = FC)
        8'hA5,
        8'h11,
        8'h22,
        8'b0000_0101, // exp_sr (I set, C preserved; adjust if D clears on 65C02 BRK)
        16'h01FD,     // top-of-stack check (adjust to your check_state stack convention)
        8'b0011_0001  // pushed SR: B (bit 4) and bit 5 set, C preserved
    );

    // Optional: verify pushed return address bytes ($1236 -> lo=$36 at $01FF, hi=$12 at $01FE)
    if (mem[16'h01FF] !== 8'h12 || mem[16'h01FE] !== 8'h36) begin
        $display("FAIL: BRK stacked PC mismatch: got %02h%02h exp 1236",
                 mem[16'h01FE], mem[16'h01FF]);
        $fatal(1);
    end
end
endtask