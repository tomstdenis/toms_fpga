task test_store_opcodes;
begin
// **** Store opcodes (STA, STX, STY, STZ) ****

    // STA ($zp) - $92
    $display("STA ($ZP), storing $A5 to $2322...");
    clear_mem();
    test_setup_zp_ind(8'h11, 16'h2322, 8'h00);
    test_setup_opcode(8'h92, 8'h11, 8'hEA);  // STA ($11) / NOP
    check_state(
        5,
        8'hA5,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR
        16'h1236,     // exp_pc
        8'hFF,        // exp_sp
        8'hA5,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'h00,        // exp_sr
        16'h2322,     // test_addr
        8'hA5         // test_mem_val
    );

    // STA $zp - $85
    $display("STA $zp, storing $A5 to $0011...");
    clear_mem();
    test_setup_opcode(8'h85, 8'h11, 8'hEA);  // STA $11 / NOP
    check_state(
        3,
        8'hA5,
        8'hxx,
        8'hxx,
        8'hxx,
        8'h00,
        16'h1236,
        8'hFF,
        8'hA5,
        8'h00,
        8'h00,
        8'h00,
        16'h0011,
        8'hA5
    );

    // STA $zp,X - $95 (8-bit ZP wrap: $F0 + $20 = $10)
    $display("STA $zp,X, storing $A5 to wrapped ZP $0010...");
    clear_mem();
    test_setup_opcode(8'h95, 8'hF0, 8'hEA);  // STA $F0,X / NOP
    check_state(
        4,
        8'hA5,
        8'h20,        // test_X
        8'hxx,
        8'hxx,
        8'h00,
        16'h1236,
        8'hFF,
        8'hA5,
        8'h20,
        8'h00,
        8'h00,
        16'h0010,
        8'hA5
    );

    // STA $oper - $8D
    $display("STA $oper, storing $A5 to $3344...");
    clear_mem();
    test_setup_opcode(8'h8D, 8'h44, 8'h33);  // STA $3344
    check_state(
        4,
        8'hA5,
        8'hxx,
        8'hxx,
        8'hxx,
        8'h00,
        16'h1237,
        8'hFF,
        8'hA5,
        8'h00,
        8'h00,
        8'h00,
        16'h3344,
        8'hA5
    );

    // STA $oper,X - $9D (page-crossing still takes full 5 cycles)
    $display("STA $oper,X, storing $A5 to $3443...");
    clear_mem();
    test_setup_opcode(8'h9D, 8'h44, 8'h33);  // STA $3344,X
    check_state(
        5,
        8'hA5,
        8'hFF,        // test_X
        8'hxx,
        8'hxx,
        8'h00,
        16'h1237,
        8'hFF,
        8'hA5,
        8'hFF,
        8'h00,
        8'h00,
        16'h3443,
        8'hA5
    );

    // STA $oper,Y - $99 (page-crossing still takes full 5 cycles)
    $display("STA $oper,Y, storing $A5 to $3443...");
    clear_mem();
    test_setup_opcode(8'h99, 8'h44, 8'h33);  // STA $3344,Y
    check_state(
        5,
        8'hA5,
        8'hxx,
        8'hFF,        // test_Y
        8'hxx,
        8'h00,
        16'h1237,
        8'hFF,
        8'hA5,
        8'h00,
        8'hFF,
        8'h00,
        16'h3443,
        8'hA5
    );

    // STA ($oper,X) - $81
    $display("STA ($oper,X), storing $A5 to $1000...");
    clear_mem();
    test_setup_opcode(8'h81, 8'hF0, 8'hEA);  // STA ($F0,X)
    test_setup_zp_ind(8'h10, 16'h1000, 8'h00);
    check_state(
        6,
        8'hA5,
        8'h20,        // test_X
        8'hxx,
        8'hxx,
        8'h00,
        16'h1236,
        8'hFF,
        8'hA5,
        8'h20,
        8'h00,
        8'h00,
        16'h1000,
        8'hA5
    );

    // STA ($oper),Y - $91 (page-crossing still takes full 6 cycles)
    $display("STA ($oper),Y, storing $A5 to $1110...");
    clear_mem();
    test_setup_opcode(8'h91, 8'h10, 8'h33);  // STA ($10),Y
    mem[16'h0010] = 8'hF0;
    mem[16'h0011] = 8'h10;
    check_state(
        6,
        8'hA5,
        8'hxx,
        8'h20,        // test_Y
        8'hxx,
        8'h00,
        16'h1236,
        8'hFF,
        8'hA5,
        8'h00,
        8'h20,
        8'h00,
        16'h1110,
        8'hA5
    );

    // STX $zp - $86
    $display("STX $zp, storing $5A to $0011...");
    clear_mem();
    test_setup_opcode(8'h86, 8'h11, 8'hEA);  // STX $11 / NOP
    check_state(
        3,
        8'hxx,
        8'h5A,        // test_X
        8'hxx,
        8'hxx,
        8'h00,
        16'h1236,
        8'hFF,
        8'h00,
        8'h5A,
        8'h00,
        8'h00,
        16'h0011,
        8'h5A
    );

    // STX $zp,Y - $96
    $display("STX $zp,Y, storing $5A to $0021...");
    clear_mem();
    test_setup_opcode(8'h96, 8'h11, 8'hEA);  // STX $11,Y / NOP
    check_state(
        4,
        8'hxx,
        8'h5A,        // test_X
        8'h10,        // test_Y
        8'hxx,
        8'h00,
        16'h1236,
        8'hFF,
        8'h00,
        8'h5A,
        8'h10,
        8'h00,
        16'h0021,
        8'h5A
    );

    // STX $oper - $8E
    $display("STX $oper, storing $5A to $3344...");
    clear_mem();
    test_setup_opcode(8'h8E, 8'h44, 8'h33);  // STX $3344
    check_state(
        4,
        8'hxx,
        8'h5A,        // test_X
        8'hxx,
        8'hxx,
        8'h00,
        16'h1237,
        8'hFF,
        8'h00,
        8'h5A,
        8'h00,
        8'h00,
        16'h3344,
        8'h5A
    );

    // STY $zp - $84
    $display("STY $zp, storing $3C to $0011...");
    clear_mem();
    test_setup_opcode(8'h84, 8'h11, 8'hEA);  // STY $11 / NOP
    check_state(
        3,
        8'hxx,
        8'hxx,
        8'h3C,        // test_Y
        8'hxx,
        8'h00,
        16'h1236,
        8'hFF,
        8'h00,
        8'h00,
        8'h3C,
        8'h00,
        16'h0011,
        8'h3C
    );

    // STY $zp,X - $94
    $display("STY $zp,X, storing $3C to $0021...");
    clear_mem();
    test_setup_opcode(8'h94, 8'h11, 8'hEA);  // STY $11,X / NOP
    check_state(
        4,
        8'hxx,
        8'h10,        // test_X
        8'h3C,        // test_Y
        8'hxx,
        8'h00,
        16'h1236,
        8'hFF,
        8'h00,
        8'h10,
        8'h3C,
        8'h00,
        16'h0021,
        8'h3C
    );

    // STY $oper - $8C
    $display("STY $oper, storing $3C to $3344...");
    clear_mem();
    test_setup_opcode(8'h8C, 8'h44, 8'h33);  // STY $3344
    check_state(
        4,
        8'hxx,
        8'hxx,
        8'h3C,        // test_Y
        8'hxx,
        8'h00,
        16'h1237,
        8'hFF,
        8'h00,
        8'h00,
        8'h3C,
        8'h00,
        16'h3344,
        8'h3C
    );

    // STZ $zp - $64 (pre-fill memory with $FF to verify zeroing)
    $display("STZ $zp, zeroing $0011...");
    clear_mem();
    mem[16'h0011] = 8'hFF;
    test_setup_opcode(8'h64, 8'h11, 8'hEA);  // STZ $11 / NOP
    check_state(
        3,
        8'hA5,        // confirm A is untouched
        8'hxx,
        8'hxx,
        8'hxx,
        8'h00,
        16'h1236,
        8'hFF,
        8'hA5,
        8'h00,
        8'h00,
        8'h00,
        16'h0011,
        8'h00
    );

    // STZ $zp,X - $74
    $display("STZ $zp,X, zeroing $0021...");
    clear_mem();
    mem[16'h0021] = 8'hFF;
    test_setup_opcode(8'h74, 8'h11, 8'hEA);  // STZ $11,X / NOP
    check_state(
        4,
        8'hA5,
        8'h10,
        8'hxx,
        8'hxx,
        8'h00,
        16'h1236,
        8'hFF,
        8'hA5,
        8'h10,
        8'h00,
        8'h00,
        16'h0021,
        8'h00
    );

    // STZ $oper - $9C
    $display("STZ $oper, zeroing $3344...");
    clear_mem();
    mem[16'h3344] = 8'hFF;
    test_setup_opcode(8'h9C, 8'h44, 8'h33);  // STZ $3344
    check_state(
        4,
        8'hA5,
        8'hxx,
        8'hxx,
        8'hxx,
        8'h00,
        16'h1237,
        8'hFF,
        8'hA5,
        8'h00,
        8'h00,
        8'h00,
        16'h3344,
        8'h00
    );

    // STZ $oper,X - $9E
    $display("STZ $oper,X, zeroing $3443...");
    clear_mem();
    mem[16'h3443] = 8'hFF;
    test_setup_opcode(8'h9E, 8'h44, 8'h33);  // STZ $3344,X
    check_state(
        5,
        8'hA5,
        8'hFF,
        8'hxx,
        8'hxx,
        8'h00,
        16'h1237,
        8'hFF,
        8'hA5,
        8'hFF,
        8'h00,
        8'h00,
        16'h3443,
        8'h00
    );
end
endtask