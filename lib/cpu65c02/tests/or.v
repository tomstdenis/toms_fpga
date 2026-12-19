task test_or_opcodes;
begin   
// **** OR opcodes ****
    // OR $(zp)
    $display("OR ($ZP), oring $80 to $81...");
    clear_mem();
    test_setup_zp_ind(8'h11, 16'h2322, 8'h81);
    test_setup_opcode(8'h12, 8'h11, 8'hEA);  // (OR ($11)) / NOP
    check_state(
        5,            // OR ($zp) takes 5 cycles
        8'h80,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h81,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // OR #imm
    $display("OR #imm, oring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h09, 8'h41, 8'hEA);  // (OR #41) / NOP
    check_state(
        2,            // OR #imm takes 2 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h41,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // OR $zp
    $display("OR $zp, oring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h05, 8'h11, 8'hEA);  // (OR $11) / NOP
    mem[16'h0011] = 8'h41; // load ZP data
    check_state(
        3,            // OR $zp takes 3 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h41,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // OR $zp,X
    $display("OR $zp,X, oring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h15, 8'h00, 8'hEA);  // (OR $00,X / NOP
    mem[16'h0011] = 8'h41; // load ZP data
    check_state(
        4,            // OR $zp,X takes 4 cycles
        8'h40,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h41,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // OR $oper
    $display("OR $oper, oring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h0D, 8'h44, 8'h33);  // (OR $3344
    mem[16'h3344] = 8'h41; // load ZP data
    check_state(
        4,            // OR $oper takes 4 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h41,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // OR $oper,X (no pentalty)
    $display("OR $oper,X no penalty, oring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h1D, 8'h44, 8'h33);  // (OR $3344,X)
    mem[16'h3344 + 16'h11] = 8'h41; // load ZP data
    check_state(
        4,            // OR $oper,X takes 4 cycles
        8'h40,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h41,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // OR $oper,X (with pentalty)
    $display("OR $oper,X with penalty, oring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h1D, 8'h44, 8'h33);  // (OR $3344,X)
    mem[16'h3344 + 16'hFF] = 8'h41; // load ZP data
    check_state(
        5,            // OR $oper,X takes 4 cycles
        8'h40,        // test_A
        8'hFF,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h41,        // exp_a
        8'hFF,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // OR $oper,Y (no pentalty)
    $display("OR $oper,Y no penalty, oring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h19, 8'h44, 8'h33);  // (OR $3344,Y)
    mem[16'h3344 + 16'h11] = 8'h41; // load ZP data
    check_state(
        4,            // OR $oper,Y takes 4 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'h11,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h41,        // exp_a
        8'h00,        // exp_x
        8'h11,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // OR $oper,Y (with pentalty)
    $display("OR $oper,Y with penalty, oring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h19, 8'h44, 8'h33);  // (OR $3344,Y)
    mem[16'h3344 + 16'hFF] = 8'h41; // load ZP data
    check_state(
        5,            // OR $oper,Y takes 4 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hFF,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h41,        // exp_a
        8'h00,        // exp_x
        8'hFF,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // OR ($oper,X)
    $display("OR ($oper,X), oring $40 to $41...");
    clear_mem();
    // we're going to set X to $20 so OR $F0,X should read the 16-bit pointer
    // stored at $10 which points to $1000 where we place $41
    test_setup_opcode(8'h01, 8'hF0, 8'h33);  // OR ($oper,X)
    test_setup_zp_ind(8'h10, 16'h1000, 8'h41);
    check_state(
        6,            // OR ($oper,X) takes 6 cycles
        8'h40,        // test_A
        8'h20,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h41,        // exp_a
        8'h20,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // OR ($oper),Y (no penalty)
    $display("OR ($oper),Y (no penalty), oring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h11, 8'h10, 8'h33);  // OR ($oper),Y
    mem[16'h0010] = 8'h00; // $10 => $1000
    mem[16'h0011] = 8'h10;
    mem[16'h1020] = 8'h41; // $41 => $1000 + Y($20)
    check_state(
        5,            // OR ($oper),Y takes 6 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'h20,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h41,        // exp_a
        8'h00,        // exp_x
        8'h20,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // OR ($oper),Y (penalty)
    $display("OR ($oper),Y (penalty), oring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h11, 8'h10, 8'h33);  // OR ($oper),Y
    mem[16'h0010] = 8'hF0; // $10 => $10F0
    mem[16'h0011] = 8'h10;
    mem[16'h1110] = 8'h41; // $41 => $10F0 + Y($20)
    check_state(
        6,            // OR ($oper),Y takes 6 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'h20,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h41,        // exp_a
        8'h00,        // exp_x
        8'h20,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

end
endtask