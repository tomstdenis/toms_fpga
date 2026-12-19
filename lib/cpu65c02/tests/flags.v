task test_flag_opcodes;
begin
    $display("CLC...");
    clear_mem();
    test_setup_opcode(8'h18, 8'hEA, 8'hEA);  // CLC / NOP / NOP
    check_state(
        2,            // CLC
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b1111_1111, // test_SR 
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1111_1110, // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("CLD...");
    clear_mem();
    test_setup_opcode(8'hD8, 8'hEA, 8'hEA);  // CLD / NOP / NOP
    check_state(
        2,            // CLD
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b1111_1111, // test_SR 
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1111_0111, // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("CLI...");
    clear_mem();
    test_setup_opcode(8'h58, 8'hEA, 8'hEA);  // CLI / NOP / NOP
    check_state(
        2,            // CLI
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b1111_1111, // test_SR 
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1111_1011, // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("CLV...");
    clear_mem();
    test_setup_opcode(8'hB8, 8'hEA, 8'hEA);  // CLV / NOP / NOP
    check_state(
        2,            // CLV
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b1111_1111, // test_SR 
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1011_1111, // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("SEC...");
    clear_mem();
    test_setup_opcode(8'h38, 8'hEA, 8'hEA);  // SEC / NOP / NOP
    check_state(
        2,            // SEC
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0000, // test_SR 
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0001, // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("SED...");
    clear_mem();
    test_setup_opcode(8'hF8, 8'hEA, 8'hEA);  // SED / NOP / NOP
    check_state(
        2,            // SED
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0000, // test_SR 
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_1000, // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("SEI...");
    clear_mem();
    test_setup_opcode(8'h78, 8'hEA, 8'hEA);  // SEI / NOP / NOP
    check_state(
        2,            // SEI
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b0000_0000, // test_SR 
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0100, // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );


end
endtask