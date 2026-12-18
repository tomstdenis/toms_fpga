task test_bit_opcodes;
begin
// **** BIT opcodes ****
    // BIT $zp
    $display("BIT $zp, A=8F, $zp => FF");
    clear_mem();
    test_setup_opcode(8'h24, 8'h10, 8'hEA);  // BIT $10 / NOP
    mem[16'h0010] = 8'hFF;
    check_state(
        3,            // BIT $zp takes 3 cycles
        8'h8F,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h8F,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000, // exp_sr (N)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // BIT $oper
    $display("BIT $oper, A=8F, $1000 => FF");
    clear_mem();
    test_setup_opcode(8'h2C, 8'h10, 8'h00);  // BIT $1000
    mem[16'h1000] = 8'hFF;
    check_state(
        4,            // BIT $oper takes 4 cycles
        8'hF0,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'hF0,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1100_0000, // exp_sr (N)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // BIT #oper
    $display("BIT #oper, A=8F, #FF");
    clear_mem();
    test_setup_opcode(8'h89, 8'hFF, 8'hEA); // BIT #$10 / NOP
    check_state(
        3,            // BIT $oper takes 3 cycles
        8'hF0,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'hF0,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1100_0000, // exp_sr (N)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // BIT oper,X
    $display("BIT oper,X, (no penalty) A=8F, mem => FF");
    clear_mem();
    test_setup_opcode(8'h3C, 8'h44, 8'h33);  // BIT $3344,X
    mem[16'h3344 + 16'h11] = 8'hFF; // load ZP data
    check_state(
        4,            // BIT $oper takes 4 cycles
        8'hF0,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'hF0,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b1100_0000, // exp_sr (N)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // BIT oper,X
    $display("BIT oper,X, (penalty) A=8F, mem => FF");
    clear_mem();
    test_setup_opcode(8'h3C, 8'h44, 8'h33);  // BIT $3344,X
    mem[16'h3344 + 16'hFF] = 8'hFF; // load ZP data
    check_state(
        5,            // BIT $oper takes 4 cycles
        8'hF0,        // test_A
        8'hFF,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'hF0,        // exp_a
        8'hFF,        // exp_x
        8'h00,        // exp_y
        8'b1100_0000, // exp_sr (N)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // BIT $zp,X
    $display("BIT $zp,X...");
    clear_mem();
    test_setup_opcode(8'h34, 8'h00, 8'hEA);  // BIT $00,X / NOP
    mem[16'h0011] = 8'hFF; // load ZP data
    check_state(
        4,            // ADC $zp,X takes 4 cycles
        8'hF0,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'hF0,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b1100_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

end
endtask