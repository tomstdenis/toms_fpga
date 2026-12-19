task test_stack_opcodes;
begin
    // PHA
    $display("PHA...");
    clear_mem();
    test_setup_opcode(8'h48, 8'hEA, 8'hEA);  // PHA / NOP / NOP
    check_state(
        3,            // PHA takes 3 cycles
        8'h37,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFE,        // exp_sp
        8'h37,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr
        16'h01FF,     // test addr
        8'h37         // test_mem_val     
    );

    // PHX
    $display("PHX...");
    clear_mem();
    test_setup_opcode(8'hDA, 8'hEA, 8'hEA);  // PHX / NOP / NOP
    check_state(
        3,            // PHX takes 3 cycles
        8'hxx,        // test_A
        8'h37,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFE,        // exp_sp
        8'h00,        // exp_a
        8'h37,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr
        16'h01FF,     // test addr
        8'h37         // test_mem_val     
    );

    // PHY
    $display("PHY...");
    clear_mem();
    test_setup_opcode(8'h5A, 8'hEA, 8'hEA);  // PHY / NOP / NOP
    check_state(
        3,            // PHY takes 3 cycles
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'h37,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFE,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h37,        // exp_y
        8'b0000_0000, // exp_sr
        16'h01FF,     // test addr
        8'h37         // test_mem_val     
    );

    // PHP
    $display("PHP...");
    clear_mem();
    test_setup_opcode(8'h08, 8'hEA, 8'hEA);  // PHP / NOP / NOP
    check_state(
        3,            // PHP takes 3 cycles
        8'hxx,        // test_A
        8'h37,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'b1100_1111, // test_SR PHP sets bits 5 and 4
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFE,        // exp_sp
        8'h00,        // exp_a
        8'h37,        // exp_x
        8'h00,        // exp_y
        8'b1100_1111, // exp_sr
        16'h01FF,     // test addr
        8'hFF         // test_mem_val     
    );

    // PLA
    $display("PLA...");
    clear_mem();
    test_setup_opcode(8'h68, 8'hEA, 8'hEA);  // PLA / NOP / NOP
    mem[16'h01FF] = 8'hFF;
    check_state(
        4,            // PLA takes 4 cycles
        8'h37,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hFE,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'hFF,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000, // exp_sr negative
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // PLX
    $display("PLX...");
    clear_mem();
    test_setup_opcode(8'hFA, 8'hEA, 8'hEA);  // PLX / NOP / NOP
    mem[16'h01FF] = 8'h00;
    check_state(
        4,            // PLX takes 4 cycles
        8'hxx,        // test_A
        8'h37,        // test_X
        8'hxx,        // test_Y
        8'hFE,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0010, // exp_sr negative
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // PLY
    $display("PLY...");
    clear_mem();
    test_setup_opcode(8'h7A, 8'hEA, 8'hEA);  // PLY / NOP / NOP
    mem[16'h01FF] = 8'h00;
    check_state(
        4,            // PLY takes 4 cycles
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'h37,        // test_Y
        8'hFE,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0010, // exp_sr negative
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // PLP
    $display("PLP...");
    clear_mem();
    test_setup_opcode(8'h28, 8'hEA, 8'hEA);  // PLP / NOP / NOP
    mem[16'h01FF] = 8'hFF;
    check_state(
        4,            // PLP takes 4 cycles
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hFE,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1235,     // exp_pc (1 byte opcode, $1234 + 1)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1100_1111, // exp_sr negative
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );


end
endtask