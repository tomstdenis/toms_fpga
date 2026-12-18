task test_and_opcodes;
begin   
// **** AND opcodes ****
    // AND $(zp)
    $display("AND ($ZP), adding $80 to $81...");
    clear_mem();
    test_setup_zp_ind(8'h11, 16'h2322, 8'h81);
    test_setup_opcode(8'h32, 8'h11, 8'hEA);  // (AND ($11)) / NOP
    check_state(
        5,            // AND ($zp) takes 5 cycles
        8'h80,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h80,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000,  // exp_sr (negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // AND #imm
    $display("AND #imm, adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h29, 8'h41, 8'hEA);  // (AND #41) / NOP
    check_state(
        2,            // AND #imm takes 2 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h40,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // AND $zp
    $display("AND $zp, adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h25, 8'h11, 8'hEA);  // (AND $11) / NOP
    mem[16'h0011] = 8'h41; // load ZP data
    check_state(
        3,            // AND $zp takes 3 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h40,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // AND $zp,X
    $display("AND $zp,X, adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h35, 8'h00, 8'hEA);  // (AND $00,X / NOP
    mem[16'h0011] = 8'h41; // load ZP data
    check_state(
        4,            // AND $zp,X takes 4 cycles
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
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // AND $oper
    $display("AND $oper, adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h2D, 8'h44, 8'h33);  // (AND $3344
    mem[16'h3344] = 8'h41; // load ZP data
    check_state(
        4,            // AND $oper takes 4 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h40,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // AND $oper,X (no pentalty)
    $display("AND $oper,X no penalty, adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h3D, 8'h44, 8'h33);  // (AND $3344,X)
    mem[16'h3344 + 16'h11] = 8'h41; // load ZP data
    check_state(
        4,            // AND $oper,X takes 4 cycles
        8'h40,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h40,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // AND $oper,X (with pentalty)
    $display("AND $oper,X with penalty, adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h3D, 8'h44, 8'h33);  // (AND $3344,X)
    mem[16'h3344 + 16'hFF] = 8'h41; // load ZP data
    check_state(
        5,            // AND $oper,X takes 4 cycles
        8'h40,        // test_A
        8'hFF,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h40,        // exp_a
        8'hFF,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // AND $oper,Y (no pentalty)
    $display("AND $oper,Y no penalty, adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h39, 8'h44, 8'h33);  // (AND $3344,Y)
    mem[16'h3344 + 16'h11] = 8'h41; // load ZP data
    check_state(
        4,            // AND $oper,Y takes 4 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'h11,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h40,        // exp_a
        8'h00,        // exp_x
        8'h11,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // AND $oper,Y (with pentalty)
    $display("AND $oper,Y with penalty, adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h39, 8'h44, 8'h33);  // (AND $3344,Y)
    mem[16'h3344 + 16'hFF] = 8'h41; // load ZP data
    check_state(
        5,            // AND $oper,Y takes 4 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hFF,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h40,        // exp_a
        8'h00,        // exp_x
        8'hFF,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // AND ($oper,X)
    $display("AND ($oper,X), adding $40 to $41...");
    clear_mem();
    // we're going to set X to $20 so AND $F0,X should read the 16-bit pointer
    // stored at $10 which points to $1000 where we place $41
    test_setup_opcode(8'h21, 8'hF0, 8'h33);  // AND ($oper,X)
    test_setup_zp_ind(8'h10, 16'h1000, 8'h41);
    check_state(
        6,            // AND ($oper,X) takes 6 cycles
        8'h40,        // test_A
        8'h20,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h40,        // exp_a
        8'h20,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // AND ($oper),Y (no penalty)
    $display("AND ($oper),Y (no penalty), adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h31, 8'h10, 8'h33);  // AND ($oper),Y
    mem[16'h0010] = 8'h00; // $10 => $1000
    mem[16'h0011] = 8'h10;
    mem[16'h1020] = 8'h41; // $41 => $1000 + Y($20)
    check_state(
        5,            // AND ($oper),Y takes 6 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'h20,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h40,        // exp_a
        8'h00,        // exp_x
        8'h20,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // AND ($oper),Y (penalty)
    $display("AND ($oper),Y (penalty), adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h31, 8'h10, 8'h33);  // AND ($oper),Y
    mem[16'h0010] = 8'hF0; // $10 => $10F0
    mem[16'h0011] = 8'h10;
    mem[16'h1110] = 8'h41; // $41 => $10F0 + Y($20)
    check_state(
        6,            // AND ($oper),Y takes 6 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'h20,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h40,        // exp_a
        8'h00,        // exp_x
        8'h20,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

end
endtask