task test_adc_opcodes;
begin
// **** ADC opcodes ****
    // ADC $(zp)
    $display("ADC ($ZP), adding $80 to $81...");
    clear_mem();
    test_setup_zp_ind(8'h11, 16'h2322, 8'h81);
    test_setup_opcode(8'h72, 8'h11, 8'hEA);  // (ADC ($11)) / NOP
    check_state(
        5,            // ADC ($zp) takes 5 cycles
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
        8'b0100_0001,  // exp_sr (expect a carry, overflow, not zero)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // ADC #imm
    $display("ADC #imm, adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h69, 8'h41, 8'hEA);  // (ADC #41) / NOP
    check_state(
        2,            // ADC #imm takes 2 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h81,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1100_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // ADC $zp
    $display("ADC $zp, adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h65, 8'h11, 8'hEA);  // (ADC $11) / NOP
    mem[16'h0011] = 8'h41; // load ZP data
    check_state(
        3,            // ADC $zp takes 3 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h81,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1100_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // ADC $zp (BDC)
    $display("ADC $zp (BDC), adding $33 to $98...");
    clear_mem();
    test_setup_opcode(8'h65, 8'h11, 8'hEA);  // (ADC $11) / NOP
    mem[16'h0011] = 8'h33; // load ZP data
    check_state(
        3,            // ADC $zp takes 3 cycles
        8'h98,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h08,        // test_SR (set D flag, C clear)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h31,        // exp_a 98 + 33 in BCD should be 31
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_1001, // exp_sr (expect carry)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // ADC $zp,X
    $display("ADC $zp,X, adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h75, 8'h00, 8'hEA);  // (ADC $00,X / NOP
    mem[16'h0011] = 8'h41; // load ZP data
    check_state(
        4,            // ADC $zp,X takes 4 cycles
        8'h40,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h81,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b1100_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // ADC $oper
    $display("ADC $oper, adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h6D, 8'h44, 8'h33);  // (ADC $3344
    mem[16'h3344] = 8'h41; // load ZP data
    check_state(
        4,            // ADC $oper takes 4 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h81,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1100_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // ADC $oper,X (no pentalty)
    $display("ADC $oper,X no penalty, adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h7D, 8'h44, 8'h33);  // (ADC $3344,X)
    mem[16'h3344 + 16'h11] = 8'h41; // load ZP data
    check_state(
        4,            // ADC $oper,X takes 4 cycles
        8'h40,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h81,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b1100_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // ADC $oper,X (with pentalty)
    $display("ADC $oper,X with penalty, adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h7D, 8'h44, 8'h33);  // (ADC $3344,X)
    mem[16'h3344 + 16'hFF] = 8'h41; // load ZP data
    check_state(
        5,            // ADC $oper,X takes 4 cycles
        8'h40,        // test_A
        8'hFF,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h81,        // exp_a
        8'hFF,        // exp_x
        8'h00,        // exp_y
        8'b1100_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // ADC $oper,Y (no pentalty)
    $display("ADC $oper,Y no penalty, adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h79, 8'h44, 8'h33);  // (ADC $3344,Y)
    mem[16'h3344 + 16'h11] = 8'h41; // load ZP data
    check_state(
        4,            // ADC $oper,Y takes 4 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'h11,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h81,        // exp_a
        8'h00,        // exp_x
        8'h11,        // exp_y
        8'b1100_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // ADC $oper,Y (with pentalty)
    $display("ADC $oper,Y with penalty, adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h79, 8'h44, 8'h33);  // (ADC $3344,Y)
    mem[16'h3344 + 16'hFF] = 8'h41; // load ZP data
    check_state(
        5,            // ADC $oper,Y takes 4 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hFF,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h81,        // exp_a
        8'h00,        // exp_x
        8'hFF,        // exp_y
        8'b1100_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // ADC ($oper,X)
    $display("ADC ($oper,X), adding $40 to $41...");
    clear_mem();
    // we're going to set X to $20 so ADC $F0,X should read the 16-bit pointer
    // stored at $10 which points to $1000 where we place $41
    test_setup_opcode(8'h61, 8'hF0, 8'h33);  // ADC ($oper,X)
    test_setup_zp_ind(8'h10, 16'h1000, 8'h41);
    check_state(
        6,            // ADC ($oper,X) takes 6 cycles
        8'h40,        // test_A
        8'h20,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h81,        // exp_a
        8'h20,        // exp_x
        8'h00,        // exp_y
        8'b1100_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // ADC ($oper),Y (no penalty)
    $display("ADC ($oper),Y (no penalty), adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h71, 8'h10, 8'h33);  // ADC ($oper),Y
    mem[16'h0010] = 8'h00; // $10 => $1000
    mem[16'h0011] = 8'h10;
    mem[16'h1020] = 8'h41; // $41 => $1000 + Y($20)
    check_state(
        5,            // ADC ($oper),Y takes 6 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'h20,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h81,        // exp_a
        8'h00,        // exp_x
        8'h20,        // exp_y
        8'b1100_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // ADC ($oper),Y (penalty)
    $display("ADC ($oper),Y (penalty), adding $40 to $41...");
    clear_mem();
    test_setup_opcode(8'h71, 8'h10, 8'h33);  // ADC ($oper),Y
    mem[16'h0010] = 8'hF0; // $10 => $10F0
    mem[16'h0011] = 8'h10;
    mem[16'h1110] = 8'h41; // $41 => $10F0 + Y($20)
    check_state(
        6,            // ADC ($oper),Y takes 6 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'h20,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'h81,        // exp_a
        8'h00,        // exp_x
        8'h20,        // exp_y
        8'b1100_0000, // exp_sr (expect overflow and negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

end
endtask