task test_sbc_opcodes;
begin
// **** SBC opcodes ****
    // SBC ($zp) - $F2: $50 - $10 (C=1 -> no borrow) = $40, C=1
    $display("SBC ($ZP), $50 - $10 (C=1)...");
    clear_mem();
    test_setup_zp_ind(8'h11, 16'h2322, 8'h10);
    test_setup_opcode(8'hF2, 8'h11, 8'hEA);  // SBC ($11) / NOP
    check_state(
        5,
        8'h50,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h01,        // test_SR (C=1: no borrow)
        16'h1236,     // exp_pc
        8'hFF,        // exp_sp
        8'h40,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0001, // exp_sr (C=1, V=0, N=0, Z=0)
        16'hxxxx,
        8'hxx
    );

    // SBC #imm - $E9: $50 - $10 (C=0 -> borrow) = $3F, C=1
    $display("SBC #imm, $50 - $10 (C=0 borrow)...");
    clear_mem();
    test_setup_opcode(8'hE9, 8'h10, 8'hEA);  // SBC #$10 / NOP
    check_state(
        2,
        8'h50,        // test_A
        8'hxx,
        8'hxx,
        8'hxx,
        8'h00,        // test_SR (C=0: borrow 1)
        16'h1236,
        8'hFF,
        8'h3F,        // exp_a
        8'h00,
        8'h00,
        8'b0000_0001, // exp_sr (C=1)
        16'hxxxx,
        8'hxx
    );

    // SBC #imm overflow - $E9: $80 - $01 (C=1) = $7F, V=1, N=0, C=1
    $display("SBC #imm overflow, $80 - $01 (C=1)...");
    clear_mem();
    test_setup_opcode(8'hE9, 8'h01, 8'hEA);  // SBC #$01 / NOP
    check_state(
        2,
        8'h80,
        8'hxx,
        8'hxx,
        8'hxx,
        8'h01,        // test_SR (C=1)
        16'h1236,
        8'hFF,
        8'h7F,        // exp_a
        8'h00,
        8'h00,
        8'b0100_0001, // exp_sr (V=1, C=1)
        16'hxxxx,
        8'hxx
    );

    // SBC $zp - $E5: $10 - $10 (C=1) = $00, Z=1, C=1
    $display("SBC $zp, $10 - $10 (C=1)...");
    clear_mem();
    test_setup_opcode(8'hE5, 8'h11, 8'hEA);  // SBC $11 / NOP
    mem[16'h0011] = 8'h10;
    check_state(
        3,
        8'h10,
        8'hxx,
        8'hxx,
        8'hxx,
        8'h01,        // test_SR (C=1)
        16'h1236,
        8'hFF,
        8'h00,        // exp_a
        8'h00,
        8'h00,
        8'b0000_0011, // exp_sr (Z=1, C=1)
        16'hxxxx,
        8'hxx
    );

    // SBC $zp (BCD) - $E5: $30 - $15 (D=1, C=1) = $15, C=1
    $display("SBC $zp (BCD), $30 - $15...");
    clear_mem();
    test_setup_opcode(8'hE5, 8'h11, 8'hEA);  // SBC $11 / NOP
    mem[16'h0011] = 8'h15;
    check_state(
        3,
        8'h30,
        8'hxx,
        8'hxx,
        8'hxx,
        8'h09,        // test_SR (D=1, C=1)
        16'h1236,
        8'hFF,
        8'h15,        // exp_a
        8'h00,
        8'h00,
        8'b0000_1001, // exp_sr (D=1, C=1)
        16'hxxxx,
        8'hxx
    );

    // SBC $zp,X - $F5: $00 - $01 (C=1) = $FF, N=1, C=0 (borrow)
    $display("SBC $zp,X, $00 - $01 (C=1)...");
    clear_mem();
    test_setup_opcode(8'hF5, 8'h00, 8'hEA);  // SBC $00,X / NOP
    mem[16'h0011] = 8'h01;
    check_state(
        4,
        8'h00,
        8'h11,
        8'hxx,
        8'hxx,
        8'h01,        // test_SR (C=1)
        16'h1236,
        8'hFF,
        8'hFF,        // exp_a
        8'h11,
        8'h00,
        8'b1000_0000, // exp_sr (N=1, C=0)
        16'hxxxx,
        8'hxx
    );

    // SBC $oper - $ED: $50 - $10 (C=1) = $40
    $display("SBC $oper, $50 - $10...");
    clear_mem();
    test_setup_opcode(8'hED, 8'h44, 8'h33);  // SBC $3344
    mem[16'h3344] = 8'h10;
    check_state(
        4,
        8'h50,
        8'hxx,
        8'hxx,
        8'hxx,
        8'h01,
        16'h1237,
        8'hFF,
        8'h40,
        8'h00,
        8'h00,
        8'b0000_0001,
        16'hxxxx,
        8'hxx
    );

    // SBC $oper,X (no penalty) - $FD
    $display("SBC $oper,X no penalty, $50 - $10...");
    clear_mem();
    test_setup_opcode(8'hFD, 8'h44, 8'h33);  // SBC $3344,X
    mem[16'h3344 + 16'h11] = 8'h10;
    check_state(
        4,
        8'h50,
        8'h11,
        8'hxx,
        8'hxx,
        8'h01,
        16'h1237,
        8'hFF,
        8'h40,
        8'h11,
        8'h00,
        8'b0000_0001,
        16'hxxxx,
        8'hxx
    );

    // SBC $oper,X (with penalty) - $FD
    $display("SBC $oper,X with penalty, $50 - $10...");
    clear_mem();
    test_setup_opcode(8'hFD, 8'h44, 8'h33);  // SBC $3344,X
    mem[16'h3344 + 16'hFF] = 8'h10;
    check_state(
        5,
        8'h50,
        8'hFF,
        8'hxx,
        8'hxx,
        8'h01,
        16'h1237,
        8'hFF,
        8'h40,
        8'hFF,
        8'h00,
        8'b0000_0001,
        16'hxxxx,
        8'hxx
    );

    // SBC $oper,Y (no penalty) - $F9
    $display("SBC $oper,Y no penalty, $50 - $10...");
    clear_mem();
    test_setup_opcode(8'hF9, 8'h44, 8'h33);  // SBC $3344,Y
    mem[16'h3344 + 16'h11] = 8'h10;
    check_state(
        4,
        8'h50,
        8'hxx,
        8'h11,
        8'hxx,
        8'h01,
        16'h1237,
        8'hFF,
        8'h40,
        8'h00,
        8'h11,
        8'b0000_0001,
        16'hxxxx,
        8'hxx
    );

    // SBC $oper,Y (with penalty) - $F9
    $display("SBC $oper,Y with penalty, $50 - $10...");
    clear_mem();
    test_setup_opcode(8'hF9, 8'h44, 8'h33);  // SBC $3344,Y
    mem[16'h3344 + 16'hFF] = 8'h10;
    check_state(
        5,
        8'h50,
        8'hxx,
        8'hFF,
        8'hxx,
        8'h01,
        16'h1237,
        8'hFF,
        8'h40,
        8'h00,
        8'hFF,
        8'b0000_0001,
        16'hxxxx,
        8'hxx
    );

    // SBC ($oper,X) - $E1
    $display("SBC ($oper,X), $50 - $10...");
    clear_mem();
    test_setup_opcode(8'hE1, 8'hF0, 8'h33);  // SBC ($F0,X)
    test_setup_zp_ind(8'h10, 16'h1000, 8'h10);
    check_state(
        6,
        8'h50,
        8'h20,
        8'hxx,
        8'hxx,
        8'h01,
        16'h1236,
        8'hFF,
        8'h40,
        8'h20,
        8'h00,
        8'b0000_0001,
        16'hxxxx,
        8'hxx
    );

    // SBC ($oper),Y (no penalty) - $F1
    $display("SBC ($oper),Y no penalty, $50 - $10...");
    clear_mem();
    test_setup_opcode(8'hF1, 8'h10, 8'h33);  // SBC ($10),Y
    mem[16'h0010] = 8'h00;
    mem[16'h0011] = 8'h10;
    mem[16'h1020] = 8'h10;
    check_state(
        5,
        8'h50,
        8'hxx,
        8'h20,
        8'hxx,
        8'h01,
        16'h1236,
        8'hFF,
        8'h40,
        8'h00,
        8'h20,
        8'b0000_0001,
        16'hxxxx,
        8'hxx
    );

    // SBC ($oper),Y (penalty) - $F1
    $display("SBC ($oper),Y penalty, $50 - $10...");
    clear_mem();
    test_setup_opcode(8'hF1, 8'h10, 8'h33);  // SBC ($10),Y
    mem[16'h0010] = 8'hF0;
    mem[16'h0011] = 8'h10;
    mem[16'h1110] = 8'h10;
    check_state(
        6,
        8'h50,
        8'hxx,
        8'h20,
        8'hxx,
        8'h01,
        16'h1236,
        8'hFF,
        8'h40,
        8'h00,
        8'h20,
        8'b0000_0001,
        16'hxxxx,
        8'hxx
    );
end
endtask