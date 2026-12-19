task test_load_opcodes;
begin
// **** LDA opcodes ****
    // LDA $(zp)
    $display("LDA ($ZP), LDA'ing zero...");
    clear_mem();
    test_setup_zp_ind(8'h11, 16'h2322, 8'h00);
    test_setup_opcode(8'hB2, 8'h11, 8'hEA);  // (LDA ($11)) / NOP
    check_state(
        5,            // LDA ($zp) takes 5 cycles
        8'hFF,        // test_A (stuff FF in to start)
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0010,  // exp_sr (zero)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // LDA #imm
    $display("LDA #imm, LDA'ing #FF...");
    clear_mem();
    test_setup_opcode(8'hA9, 8'hFF, 8'hEA);  // (LDA #41) / NOP
    check_state(
        2,            // LDA #imm takes 2 cycles
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'hFF,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000, // exp_sr (expect neg)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // LDA $zp
    $display("LDA $zp, LDA'ing #FF...");
    clear_mem();
    test_setup_opcode(8'hA5, 8'h11, 8'hEA);  // (LDA $11) / NOP
    mem[16'h0011] = 8'hFF; // load ZP data
    check_state(
        3,            // LDA $zp takes 3 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'hFF,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000, // exp_sr (expect negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // LDA $zp,X
    $display("LDA $zp,X, LDA'ing #FF...");
    clear_mem();
    test_setup_opcode(8'hB5, 8'h00, 8'hEA);  // (LDA $00,X / NOP
    mem[16'h0011] = 8'hFF; // load ZP data
    check_state(
        4,            // LDA $zp,X takes 4 cycles
        8'h40,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
        8'hFF,        // exp_sp
        8'hFF,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000, // exp_sr (expect negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // LDA $oper
    $display("LDA $oper, LDA'ing #FF...");
    clear_mem();
    test_setup_opcode(8'hAD, 8'h44, 8'h33);  // (LDA $3344)
    mem[16'h3344] = 8'hFF; // load ZP data
    check_state(
        4,            // LDA $oper takes 4 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'hFF,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000, // exp_sr (expect negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // LDA $oper,X (no pentalty)
    $display("LDA $oper,X no penalty, LDA'ing #FF...");
    clear_mem();
    test_setup_opcode(8'hBD, 8'h44, 8'h33);  // (LDA $3344,X)
    mem[16'h3344 + 16'h11] = 8'hFF; // load ZP data
    check_state(
        4,            // LDA $oper,X takes 4 cycles
        8'h40,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'hFF,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000, // exp_sr (expect negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // LDA $oper,X (with pentalty)
    $display("LDA $oper,X with penalty, LDA'ing #FF...");
    clear_mem();
    test_setup_opcode(8'hBD, 8'h44, 8'h33);  // (LDA $3344,X)
    mem[16'h3344 + 16'hFF] = 8'hFF; // load ZP data
    check_state(
        5,            // LDA $oper,X takes 4 cycles
        8'h40,        // test_A
        8'hFF,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'hFF,        // exp_a
        8'hFF,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000, // exp_sr (expect negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // LDA $oper,Y (no pentalty)
    $display("LDA $oper,Y no penalty, LDA'ing #FF...");
    clear_mem();
    test_setup_opcode(8'hB9, 8'h44, 8'h33);  // (LDA $3344,Y)
    mem[16'h3344 + 16'h11] = 8'hFF; // load ZP data
    check_state(
        4,            // LDA $oper,Y takes 4 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'h11,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'hFF,        // exp_a
        8'h00,        // exp_x
        8'h11,        // exp_y
        8'b1000_0000, // exp_sr (expect negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // LDA $oper,Y (with pentalty)
    $display("LDA $oper,Y with penalty, LDA'ing #FF...");
    clear_mem();
    test_setup_opcode(8'hB9, 8'h44, 8'h33);  // (LDA $3344,Y)
    mem[16'h3344 + 16'hFF] = 8'hFF; // load ZP data
    check_state(
        5,            // LDA $oper,Y takes 4 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'hFF,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'hFF,        // exp_a
        8'h00,        // exp_x
        8'hFF,        // exp_y
        8'b1000_0000, // exp_sr (expect negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // LDA ($oper,X)
    $display("LDA ($oper,X), LDA'ing #FF...");
    clear_mem();
    // we're going to set X to $20 so LDA $F0,X should read the 16-bit pointer
    // stored at $10 which points to $1000 where we place $41
    test_setup_opcode(8'hA1, 8'hF0, 8'h33);  // LDA ($oper,X)
    test_setup_zp_ind(8'h10, 16'h1000, 8'hFF);
    check_state(
        6,            // LDA ($oper,X) takes 6 cycles
        8'h40,        // test_A
        8'h20,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'hFF,        // exp_a
        8'h20,        // exp_x
        8'h00,        // exp_y
        8'b1000_0000, // exp_sr (expect negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // LDA ($oper),Y (no penalty)
    $display("LDA ($oper),Y (no penalty), LDA'ing #FF...");
    clear_mem();
    test_setup_opcode(8'hB1, 8'h10, 8'h33);  // LDA ($oper),Y
    mem[16'h0010] = 8'h00; // $10 => $1000
    mem[16'h0011] = 8'h10;
    mem[16'h1020] = 8'hFF; // $FF => $1000 + Y($20)
    check_state(
        5,            // LDA ($oper),Y takes 6 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'h20,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'hFF,        // exp_a
        8'h00,        // exp_x
        8'h20,        // exp_y
        8'b1000_0000, // exp_sr (expect negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // LDA ($oper),Y (penalty)
    $display("LDA ($oper),Y (penalty), LDA'ing #FF...");
    clear_mem();
    test_setup_opcode(8'hB1, 8'h10, 8'h33);  // LDA ($oper),Y
    mem[16'h0010] = 8'hF0; // $10 => $10F0
    mem[16'h0011] = 8'h10;
    mem[16'h1110] = 8'hFF; // $FF => $10F0 + Y($20)
    check_state(
        6,            // LDA ($oper),Y takes 6 cycles
        8'h40,        // test_A
        8'hxx,        // test_X
        8'h20,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1236,     // exp_pc (2 byte opcode, $1234 + 3)
        8'hFF,        // exp_sp
        8'hFF,        // exp_a
        8'h00,        // exp_x
        8'h20,        // exp_y
        8'b1000_0000, // exp_sr (expect negative)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

end
endtask
