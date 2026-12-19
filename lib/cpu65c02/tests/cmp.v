task test_cmp_opcodes;
begin
    $display("CMP #10 (A=#10)...");
    clear_mem();
    test_setup_opcode(8'hC9, 8'h10, 8'hEA);  // CMP #10 / NOP
    check_state(
        2,            // CMP #10
        8'h10,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0000, // test_SR 
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h10,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0011, // exp_sr (should be >= and EQ)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("CMP #10 (A=#09)...");
    clear_mem();
    test_setup_opcode(8'hC9, 8'h10, 8'hEA);  // CMP #10 / NOP
    check_state(
        2,            // CMP #10
        8'h09,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0000, // test_SR 
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h09,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000, // exp_sr (negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("CPX #10 (X=11)...");
    clear_mem();
    test_setup_opcode(8'hE0, 8'h10, 8'hEA);  // CPX #10 / NOP
    check_state(
        2,            // CPX #10
        8'hxx,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0000, // test_SR 
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b0000_0001, // exp_sr (should be >=)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("CPY #10 (Y=11)...");
    clear_mem();
    test_setup_opcode(8'hC0, 8'h10, 8'hEA);  // CPY #10 / NOP
    check_state(
        2,            // CPY #10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'h11,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0000, // test_SR 
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h11,        // exp_y
        8'b0000_0001, // exp_sr (should be >=)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // TODO: I don't test all the addressing modes...

end
endtask