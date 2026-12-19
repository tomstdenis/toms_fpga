task test_incdec_opcodes;
begin
// **** INC/DEC opcodes ****
    // INC A
    $display("INC A, A = $FF");
    clear_mem();
    test_setup_opcode(8'h1A, 8'hEF, 8'hEA);  // INC A / NOP / NOP
    check_state(
        2,            // INC A takes 2 cycles
        8'hFF,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0010, // exp_sr (Z)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // INX
    $display("INX, X = $7F");
    clear_mem();
    test_setup_opcode(8'hE8, 8'hEF, 8'hEA);  // INX / NOP / NOP
    check_state(
        2,            // INX takes 2 cycles
        8'hxx,        // test_A
        8'h7F,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h80,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000, // exp_sr (N)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // INY
    $display("INY, Y = $7F");
    clear_mem();
    test_setup_opcode(8'hC8, 8'hEF, 8'hEA);  // INY / NOP / NOP
    check_state(
        2,            // INY takes 2 cycles
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'h7F,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h80,        // exp_y
        8'b1000_0000, // exp_sr (N)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // DEC A
    $display("DEC A, A = $00");
    clear_mem();
    test_setup_opcode(8'h3A, 8'hEF, 8'hEA);  // DEC A / NOP / NOP
    check_state(
        2,            // DEC A takes 2 cycles
        8'h00,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'hFF,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000, // exp_sr (N)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // DEX
    $display("DEX, X = $01");
    clear_mem();
    test_setup_opcode(8'hCA, 8'hEF, 8'hEA);  // DEX / NOP / NOP
    check_state(
        2,            // DEX takes 2 cycles
        8'hxx,        // test_A
        8'h01,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0010, // exp_sr (Z)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // DEX
    $display("DEY, Y = $02");
    clear_mem();
    test_setup_opcode(8'h88, 8'hEF, 8'hEA);  // DEY / NOP / NOP
    check_state(
        2,            // DEY takes 2 cycles
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'h02,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h01,        // exp_y
        8'b0000_0000, // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // DEC $zp
    $display("DEC $10");
    clear_mem();
    test_setup_opcode(8'hC6, 8'h10, 8'hEA);  // DEC $10 / NOP
    mem[16'h0010] = 8'h05;
    check_state(
        5,            // DEC $zp takes 5 cycles
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr
        16'h0010,     // test addr
        8'h04         // test_mem_val     
    );

    // INC $zp
    $display("INC $10");
    clear_mem();
    test_setup_opcode(8'hE6, 8'h10, 8'hEA);  // INC $10 / NOP
    mem[16'h0010] = 8'h05;
    check_state(
        5,            // INC $zp takes 5 cycles
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr
        16'h0010,     // test addr
        8'h06         // test_mem_val     
    );

    // DEC $zp,X
    $display("DEC $10,X");
    clear_mem();
    test_setup_opcode(8'hD6, 8'h10, 8'hEA);  // DEC $10,X / NOP
    mem[16'h0020] = 8'h05;
    check_state(
        6,            // DEC $zp,X takes 6 cycles
        8'hxx,        // test_A
        8'h10,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h10,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr
        16'h0020,     // test addr
        8'h04         // test_mem_val     
    );

    // INC $zp,X
    $display("INC $10,X");
    clear_mem();
    test_setup_opcode(8'hF6, 8'h10, 8'hEA);  // INC $10,X / NOP
    mem[16'h0020] = 8'h05;
    check_state(
        6,            // INC $zp,X takes 6 cycles
        8'hxx,        // test_A
        8'h10,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h10,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr
        16'h0020,     // test addr
        8'h06         // test_mem_val     
    );

    // DEC $oper
    $display("DEC $1000");
    clear_mem();
    test_setup_opcode(8'hCE, 8'h00, 8'h10);  // DEC $1000
    mem[16'h1000] = 8'h05;
    check_state(
        6,            // DEC $oper takes 6 cycles
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr
        16'h1000,     // test addr
        8'h04         // test_mem_val     
    );

    // INC $oper
    $display("INC $1000");
    clear_mem();
    test_setup_opcode(8'hEE, 8'h00, 8'h10);  // INC $1000
    mem[16'h1000] = 8'h05;
    check_state(
        6,            // INC $oper takes 6 cycles
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr
        16'h1000,     // test addr
        8'h06         // test_mem_val     
    );

    // DEC $oper,X
    $display("DEC $1000,X");
    clear_mem();
    test_setup_opcode(8'hDE, 8'h00, 8'h10);  // DEC $1000,X
    mem[16'h1020] = 8'h05;
    check_state(
        7,            // DEC $oper,X takes 7 cycles
        8'hxx,        // test_A
        8'h20,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h20,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr
        16'h1020,     // test addr
        8'h04         // test_mem_val     
    );

    // INC $oper,X
    $display("INC $1000,X");
    clear_mem();
    test_setup_opcode(8'hFE, 8'h00, 8'h10);  // INC $1000,X
    mem[16'h1020] = 8'h05;
    check_state(
        7,            // INC $oper,X takes 7 cycles
        8'hxx,        // test_A
        8'h20,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h20,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr
        16'h1020,     // test addr
        8'h06         // test_mem_val     
    );

end
endtask