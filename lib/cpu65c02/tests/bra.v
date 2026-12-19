task test_bra_opcode;
begin
    // BRA #81
    $display("BRA #81 penalty...");
    clear_mem();
    test_setup_opcode(8'h80, 8'h81, 8'hEA);  // BRA #81 / NOP
    check_state(
        4,            // BRA #81
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h11B7,     // exp_pc (2 byte opcode, $1234 + 2 + $81 jump)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000,  // exp_sr (carry)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("BRA #10 no penalty...");
    clear_mem();
    test_setup_opcode(8'h80, 8'h10, 8'hEA);  // BRA #10 / NOP
    check_state(
        3,            // BRA #10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1246,     // exp_pc (2 byte opcode, $1234 + 2 + $10 jump)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000,  // exp_sr (carry)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("BCC #10 taken...");
    clear_mem();
    test_setup_opcode(8'h90, 8'h10, 8'hEA);  // BCC #10 / NOP
    check_state(
        3,            // BCC #10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0000, // test_SR (clear flags)
        16'h1246,     // exp_pc (2 byte opcode, $1234 + 2 + $10 jump)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("BCC #10 not taken...");
    clear_mem();
    test_setup_opcode(8'h90, 8'h10, 8'hEA);  // BCC #10 / NOP
    check_state(
        2,            // BCC #10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0001, // test_SR (carry)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0001,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("BCC #81 taken penalty...");
    clear_mem();
    test_setup_opcode(8'h90, 8'h81, 8'hEA);  // BCC #81 / NOP
    check_state(
        4,            // BCC #81
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0000, // test_SR (clear flags)
        16'h11B7,     // exp_pc (2 byte opcode, $1234 + 2 + $81 jump)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("BCS #10 taken...");
    clear_mem();
    test_setup_opcode(8'hB0, 8'h10, 8'hEA);  // BCS #10 / NOP
    check_state(
        3,            // BCS #10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0001, // test_SR (carry)
        16'h1246,     // exp_pc (2 byte opcode, $1234 + 2 + $10 jump)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0001,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("BCS #10 not taken...");
    clear_mem();
    test_setup_opcode(8'hB0, 8'h10, 8'hEA);  // BCS #10 / NOP
    check_state(
        2,            // BCS #10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0000, // test_SR (clear)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("BEQ #10 taken...");
    clear_mem();
    test_setup_opcode(8'hF0, 8'h10, 8'hEA);  // BEQ #10 / NOP
    check_state(
        3,            // BEQ #10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0010, // test_SR (carry)
        16'h1246,     // exp_pc (2 byte opcode, $1234 + 2 + $10 jump)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0010,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("BEQ #10 not taken...");
    clear_mem();
    test_setup_opcode(8'hF0, 8'h10, 8'hEA);  // BEQ #10 / NOP
    check_state(
        2,            // BCS #10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0000, // test_SR (clear)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("BNE #10 taken...");
    clear_mem();
    test_setup_opcode(8'hD0, 8'h10, 8'hEA);  // BNE #10 / NOP
    check_state(
        3,            // BNE #10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0000, // test_SR (carry)
        16'h1246,     // exp_pc (2 byte opcode, $1234 + 2 + $10 jump)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("BNE #10 not taken...");
    clear_mem();
    test_setup_opcode(8'hD0, 8'h10, 8'hEA);  // BNE #10 / NOP
    check_state(
        2,            // BCS #10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0010, // test_SR (clear)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0010,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("BMI #10 taken...");
    clear_mem();
    test_setup_opcode(8'h30, 8'h10, 8'hEA);  // BMI #10 / NOP
    check_state(
        3,            // BMI #10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b1000_0000, // test_SR (neg)
        16'h1246,     // exp_pc (2 byte opcode, $1234 + 2 + $10 jump)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("BMI #10 not taken...");
    clear_mem();
    test_setup_opcode(8'h30, 8'h10, 8'hEA);  // BMI #10 / NOP
    check_state(
        2,            // BMI #10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0000, // test_SR (clear)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("BPL #10 taken...");
    clear_mem();
    test_setup_opcode(8'h10, 8'h10, 8'hEA);  // BPL #10 / NOP
    check_state(
        3,            // BPL #10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0000, // test_SR (clear)
        16'h1246,     // exp_pc (2 byte opcode, $1234 + 2 + $10 jump)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("BPL #10 not taken...");
    clear_mem();
    test_setup_opcode(8'h10, 8'h10, 8'hEA);  // BPL #10 / NOP
    check_state(
        2,            // BPL #10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b1000_0000, // test_SR (neg)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("BVS #10 taken...");
    clear_mem();
    test_setup_opcode(8'h70, 8'h10, 8'hEA);  // BVS #10 / NOP
    check_state(
        3,            // BVS #10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0100_0000, // test_SR (overflow)
        16'h1246,     // exp_pc (2 byte opcode, $1234 + 2 + $10 jump)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0100_0000,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("BVS #10 not taken...");
    clear_mem();
    test_setup_opcode(8'h70, 8'h10, 8'hEA);  // BVS #10 / NOP
    check_state(
        2,            // BVS #10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0000, // test_SR (clear)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("BVC #10 taken...");
    clear_mem();
    test_setup_opcode(8'h50, 8'h10, 8'hEA);  // BVC #10 / NOP
    check_state(
        3,            // BVC #10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0000, // test_SR (overflow)
        16'h1246,     // exp_pc (2 byte opcode, $1234 + 2 + $10 jump)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("BVC #10 not taken...");
    clear_mem();
    test_setup_opcode(8'h50, 8'h10, 8'hEA);  // BVC #10 / NOP
    check_state(
        2,            // BVC #10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0100_0000, // test_SR (clear)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0100_0000,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

end
endtask