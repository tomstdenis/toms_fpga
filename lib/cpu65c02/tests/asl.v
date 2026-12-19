task test_asl_opcodes;
begin   
// **** ASL opcodes ****
    // ASL A
    $display("ASL A...A=$80");
    clear_mem();
    test_setup_opcode(8'h0A, 8'hEA, 8'hEA);  // ASL A / NOP / NOP
    check_state(
        2,            // ASL A
        8'h80,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0011,  // exp_sr (carry)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );
    // ASL A
    $display("ASL A...A=$7F");
    clear_mem();
    test_setup_opcode(8'h0A, 8'hEA, 8'hEA);  // ASL A / NOP / NOP
    check_state(
        2,            // ASL A
        8'h7F,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'hFE,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000,  // exp_sr (negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );


    // ASL $zp
    $display("ASL $zp...");
    clear_mem();
    test_setup_opcode(8'h06, 8'h10, 8'hEA);  // ASL $10 / NOP
    mem[16'h0010] = 8'h7F;
    check_state(
        5,            // ASL $10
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
        8'b1000_0000,  // exp_sr (negative)
        16'h0010,     // test addr
        8'hFE         // test_mem_val     
    );

    // ASL $zp,X
    $display("ASL $00,X (X=$11)...");
    clear_mem();
    test_setup_opcode(8'h16, 8'h00, 8'hEA);  // (ASL $00,X / NOP
    mem[16'h0011] = 8'h7F; // load ZP data
    check_state(
        6,            // ASL $zp,X takes 6 cycles
        8'h40,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h40,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000, // exp_sr (expect overflow and negative)
        16'h0011,     // test addr
        8'hFE         // test_mem_val     
    );

    // ASL $oper
    $display("ASL $1000...");
    clear_mem();
    test_setup_opcode(8'h0E, 8'h00, 8'h10);  // ASL $1000
    mem[16'h1000] = 8'h7F; // load ZP data
    check_state(
        6,            // ASL $zp,X takes 6 cycles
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
        8'b1000_0000, // exp_sr (negative)
        16'h1000,     // test addr
        8'hFE         // test_mem_val     
    );

    // ASL $oper,X
    $display("ASL $1000,X...");
    clear_mem();
    test_setup_opcode(8'h1E, 8'h44, 8'h33);  // ASL $3344,X
    mem[16'h3344 + 16'h11] = 8'h7F; // load ZP data
    check_state(
        6,            // ASL $zp,X takes 6 cycles
        8'hxx,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000, // exp_sr (negative)
        16'h3355,     // test addr
        8'hFE         // test_mem_val     
    );

end
endtask