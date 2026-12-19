task test_rotate_opcodes;
begin
// **** ROL opcodes ****
    // ROL A
    $display("ROL A...A=$80/C=1");
    clear_mem();
    test_setup_opcode(8'h2A, 8'hEA, 8'hEA);  // ROL A / NOP / NOP
    check_state(
        2,            // ROL A
        8'h80,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h01,        // test_SR carry
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'h01,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0001,  // exp_sr (carry)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );
    // ROL A
    $display("ROL A...A=$7F/C=1");
    clear_mem();
    test_setup_opcode(8'h2A, 8'hEA, 8'hEA);  // ROL A / NOP / NOP
    check_state(
        2,            // ROL A
        8'h7F,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h01,        // test_SR carry
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'hFF,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000,  // exp_sr (negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // ROL $zp
    $display("ROL $zp...");
    clear_mem();
    test_setup_opcode(8'h26, 8'h10, 8'hEA);  // ROL $10 / NOP
    mem[16'h0010] = 8'h7F;
    check_state(
        5,            // ROL $10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h01,        // test_SR carry
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000,  // exp_sr (negative)
        16'h0010,     // test addr
        8'hFF         // test_mem_val     
    );

    // ROL $zp,X
    $display("ROL $00,X (X=$11)...");
    clear_mem();
    test_setup_opcode(8'h36, 8'h00, 8'hEA);  // (ROL $00,X / NOP
    mem[16'h0011] = 8'h7F; // load ZP data
    check_state(
        6,            // ROL $zp,X takes 6 cycles
        8'h40,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h01,        // test_SR carry
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h40,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000, // exp_sr (expect overflow and negative)
        16'h0011,     // test addr
        8'hFF         // test_mem_val     
    );

    // ROL $oper
    $display("ROL $1000...");
    clear_mem();
    test_setup_opcode(8'h2E, 8'h00, 8'h10);  // ROL $1000
    mem[16'h1000] = 8'h7F; // load ZP data
    check_state(
        6,            // ROL $zp,X takes 6 cycles
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h01,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000, // exp_sr (negative)
        16'h1000,     // test addr
        8'hFF         // test_mem_val     
    );

    // ROL $oper,X
    $display("ROL $1000,X...");
    clear_mem();
    test_setup_opcode(8'h3E, 8'h44, 8'h33);  // ROL $3344,X
    mem[16'h3344 + 16'h11] = 8'h7F; // load ZP data
    check_state(
        7,            // ROL $zp,X takes 7 cycles
        8'hxx,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h01,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000, // exp_sr (negative)
        16'h3355,     // test addr
        8'hFF         // test_mem_val     
    );

// **** ROR opcodes ****
    // ROR A
    $display("ROR A...A=$80/C=1");
    clear_mem();
    test_setup_opcode(8'h6A, 8'hEA, 8'hEA);  // ROR A / NOP / NOP
    check_state(
        2,            // ROR A
        8'h80,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h01,        // test_SR carry
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'hC0,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000,  // exp_sr (carry)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );
    // ROR A
    $display("ROR A...A=$7F/C=1");
    clear_mem();
    test_setup_opcode(8'h6A, 8'hEA, 8'hEA);  // ROR A / NOP / NOP
    check_state(
        2,            // ROR A
        8'h7F,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h01,        // test_SR carry
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'hBF,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0001,  // exp_sr (negative/carry)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // ROR $zp
    $display("ROR $zp...");
    clear_mem();
    test_setup_opcode(8'h66, 8'h10, 8'hEA);  // ROR $10 / NOP
    mem[16'h0010] = 8'h7F;
    check_state(
        5,            // ROR $10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h01,        // test_SR carry
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0001,  // exp_sr (negative/carry)
        16'h0010,     // test addr
        8'hBF         // test_mem_val     
    );

    // ROR $zp,X
    $display("ROR $00,X (X=$11)...");
    clear_mem();
    test_setup_opcode(8'h76, 8'h00, 8'hEA);  // (ROR $00,X / NOP
    mem[16'h0011] = 8'h7F; // load ZP data
    check_state(
        6,            // ROR $zp,X takes 6 cycles
        8'h40,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h01,        // test_SR carry
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h40,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b1000_0001, // exp_sr (expect overflow and negative)
        16'h0011,     // test addr
        8'hBF         // test_mem_val     
    );

    // ROR $oper
    $display("ROR $1000...");
    clear_mem();
    test_setup_opcode(8'h6E, 8'h00, 8'h10);  // ROR $1000
    mem[16'h1000] = 8'h7F; // load ZP data
    check_state(
        6,            // ROR $zp,X takes 6 cycles
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h01,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0001, // exp_sr (negative)
        16'h1000,     // test addr
        8'hBF         // test_mem_val     
    );

    // ROR $oper,X
    $display("ROR $1000,X...");
    clear_mem();
    test_setup_opcode(8'h7E, 8'h44, 8'h33);  // ROR $3344,X
    mem[16'h3344 + 16'h11] = 8'h7F; // load ZP data
    check_state(
        7,            // ROR $zp,X takes 7 cycles
        8'hxx,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h01,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b1000_0001, // exp_sr (negative)
        16'h3355,     // test addr
        8'hBF         // test_mem_val     
    );
end
endtask