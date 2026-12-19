task test_eor_opcodes;
begin   
// **** EOR opcodes ****
    // EOR $(zp)
    $display("EOR ($ZP), xoring $80 to $81...");
    clear_mem();
    test_setup_zp_ind(8'h11, 16'h2322, 8'h81);
    test_setup_opcode(8'h52, 8'h11, 8'hEA);  // (EOR ($11)) / NOP
    check_state(
        5,            // EOR ($zp) takes 5 cycles
        8'h80,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h01,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // EOR #imm
    $display("EOR #imm, xoring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h49, 8'h41, 8'hEA);  // (EOR #41) / NOP
    check_state(
        2,            // EOR #imm takes 2 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h01,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // EOR $zp
    $display("EOR $zp, xoring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h45, 8'h11, 8'hEA);  // (EOR $11) / NOP
    mem[16'h0011] = 8'h41; // load ZP data
    check_state(
        3,            // EOR $zp takes 3 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h01,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // EOR $zp,X
    $display("EOR $zp,X, xoring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h55, 8'h00, 8'hEA);  // (EOR $00,X / NOP
    mem[16'h0011] = 8'h41; // load ZP data
    check_state(
        4,            // EOR $zp,X takes 4 cycles
        8'h40,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h01,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // EOR $oper
    $display("EOR $oper, xoring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h4D, 8'h44, 8'h33);  // (EOR $3344
    mem[16'h3344] = 8'h41; // load ZP data
    check_state(
        4,            // EOR $oper takes 4 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h01,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // EOR $oper,X (no pentalty)
    $display("EOR $oper,X no penalty, xoring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h5D, 8'h44, 8'h33);  // (EOR $3344,X)
    mem[16'h3344 + 16'h11] = 8'h41; // load ZP data
    check_state(
        4,            // EOR $oper,X takes 4 cycles
        8'h40,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h01,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // EOR $oper,X (with pentalty)
    $display("EOR $oper,X with penalty, xoring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h5D, 8'h44, 8'h33);  // (EOR $3344,X)
    mem[16'h3344 + 16'hFF] = 8'h41; // load ZP data
    check_state(
        5,            // EOR $oper,X takes 4 cycles
        8'h40,        // test_A
        8'hFF,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h01,        // exp_a
        8'hFF,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // EOR $oper,Y (no pentalty)
    $display("EOR $oper,Y no penalty, xoring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h59, 8'h44, 8'h33);  // (EOR $3344,Y)
    mem[16'h3344 + 16'h11] = 8'h41; // load ZP data
    check_state(
        4,            // EOR $oper,Y takes 4 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'h11,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h01,        // exp_a
        8'h00,        // exp_x
        8'h11,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // EOR $oper,Y (with pentalty)
    $display("EOR $oper,Y with penalty, xoring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h59, 8'h44, 8'h33);  // (EOR $3344,Y)
    mem[16'h3344 + 16'hFF] = 8'h41; // load ZP data
    check_state(
        5,            // EOR $oper,Y takes 4 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hFF,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h01,        // exp_a
        8'h00,        // exp_x
        8'hFF,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // EOR ($oper,X)
    $display("EOR ($oper,X), xoring $40 to $41...");
    clear_mem();
    // we're going to set X to $20 so EOR $F0,X should read the 16-bit pointer
    // stored at $10 which points to $1000 where we place $41
    test_setup_opcode(8'h41, 8'hF0, 8'h33);  // EOR ($oper,X)
    test_setup_zp_ind(8'h10, 16'h1000, 8'h41);
    check_state(
        6,            // EOR ($oper,X) takes 6 cycles
        8'h40,        // test_A
        8'h20,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h01,        // exp_a
        8'h20,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // EOR ($oper),Y (no penalty)
    $display("EOR ($oper),Y (no penalty), xoring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h51, 8'h10, 8'h33);  // EOR ($oper),Y
    mem[16'h0010] = 8'h00; // $10 => $1000
    mem[16'h0011] = 8'h10;
    mem[16'h1020] = 8'h41; // $41 => $1000 + Y($20)
    check_state(
        5,            // EOR ($oper),Y takes 6 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'h20,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h01,        // exp_a
        8'h00,        // exp_x
        8'h20,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // EOR ($oper),Y (penalty)
    $display("EOR ($oper),Y (penalty), xoring $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h51, 8'h10, 8'h33);  // EOR ($oper),Y
    mem[16'h0010] = 8'hF0; // $10 => $10F0
    mem[16'h0011] = 8'h10;
    mem[16'h1110] = 8'h41; // $41 => $10F0 + Y($20)
    check_state(
        6,            // EOR ($oper),Y takes 6 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'h20,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h01,        // exp_a
        8'h00,        // exp_x
        8'h20,        // exp_y
        8'b0000_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

end
endtask