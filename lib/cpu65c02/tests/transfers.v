task test_transfer_opcodes;
begin
// **** Transfer opcodes (TAX, TAY, TXA, TYA, TSX, TXS) ****

    // TAX - $AA: A=$80 -> X=$80 (N=1, Z=0)
    $display("TAX, transferring $80 from A to X...");
    clear_mem();
    test_setup_opcode(8'hAA, 8'hEA, 8'hEA);  // TAX / NOP
    check_state(
        2,
        8'h80,        // test_A
        8'h00,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR
        16'h1235,     // exp_pc (1-byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'h80,        // exp_a
        8'h80,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000, // exp_sr (N=1)
        16'hxxxx,
        8'hxx
    );

    // TAY - $A8: A=$00 -> Y=$00 (Z=1, N=0)
    $display("TAY, transferring $00 from A to Y...");
    clear_mem();
    test_setup_opcode(8'hA8, 8'hEA, 8'hEA);  // TAY / NOP
    check_state(
        2,
        8'h00,        // test_A
        8'hxx,
        8'h55,        // test_Y
        8'hxx,
        8'b1000_0000, // test_SR (pre-set N to verify clear)
        16'h1235,
        8'hFF,
        8'h00,
        8'h00,
        8'h00,
        8'b0000_0010, // exp_sr (Z=1)
        16'hxxxx,
        8'hxx
    );

    // TXA - $8A: X=$3C -> A=$3C (N=0, Z=0)
    $display("TXA, transferring $3C from X to A...");
    clear_mem();
    test_setup_opcode(8'h8A, 8'hEA, 8'hEA);  // TXA / NOP
    check_state(
        2,
        8'h00,        // test_A
        8'h3C,        // test_X
        8'hxx,
        8'hxx,
        8'b0000_0010, // test_SR (pre-set Z to verify clear)
        16'h1235,
        8'hFF,
        8'h3C,
        8'h3C,
        8'h00,
        8'b0000_0000, // exp_sr
        16'hxxxx,
        8'hxx
    );

    // TYA - $98: Y=$FF -> A=$FF (N=1, Z=0)
    $display("TYA, transferring $FF from Y to A...");
    clear_mem();
    test_setup_opcode(8'h98, 8'hEA, 8'hEA);  // TYA / NOP
    check_state(
        2,
        8'h00,        // test_A
        8'hxx,
        8'hFF,        // test_Y
        8'hxx,
        8'h00,
        16'h1235,
        8'hFF,
        8'hFF,
        8'h00,
        8'hFF,
        8'b1000_0000, // exp_sr (N=1)
        16'hxxxx,
        8'hxx
    );

    // TSX - $BA: SP=$00 -> X=$00 (Z=1, N=0)
    $display("TSX, transferring $00 from SP to X...");
    clear_mem();
    test_setup_opcode(8'hBA, 8'hEA, 8'hEA);  // TSX / NOP
    check_state(
        2,
        8'hxx,
        8'h55,        // test_X
        8'hxx,
        8'h00,        // test_SP
        8'h00,
        16'h1235,
        8'h00,        // exp_sp
        8'h00,
        8'h00,        // exp_x
        8'h00,
        8'b0000_0010, // exp_sr (Z=1)
        16'hxxxx,
        8'hxx
    );

    // TXS - $9A: X=$80 -> SP=$80 (flags unchanged!)
    $display("TXS, transferring $80 from X to SP without touching SR...");
    clear_mem();
    test_setup_opcode(8'h9A, 8'hEA, 8'hEA);  // TXS / NOP
    check_state(
        2,
        8'hxx,
        8'h80,        // test_X
        8'hxx,
        8'hFF,        // test_SP
        8'b0100_0101, // test_SR (V, I, C set)
        16'h1235,
        8'h80,        // exp_sp
        8'h00,
        8'h80,
        8'h00,
        8'b0100_0101, // exp_sr (unchanged)
        16'hxxxx,
        8'hxx
    );
end
endtask