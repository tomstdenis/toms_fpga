task test_bbrbbs_opcodes;
begin   
// **** BBR/BBS opcodes ****
    // BBR3 $10
    $display("BBR3 $10...");
    clear_mem();
    test_setup_opcode(8'h3F, 8'h20, 8'h10);  // BBR3 $20,#$10
    mem[16'h0020] = 8'h08;
    check_state(
        5,            // BBR3 $20,#10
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
        8'b0000_0000,  // exp_sr (carry)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // BBS2 $23
    $display("BBS2 $23 no penalty...");
    clear_mem();
    test_setup_opcode(8'hBF, 8'h23, 8'h10);  // BBS2 $23,#$10
    mem[16'h0023] = 8'h08;
    check_state(
        6,            // BBS2 $23,#10
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1247,     // exp_pc (3 byte opcode, $1234 + 3 + $10 jump)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000,  // exp_sr (carry)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    // BBS2 $23
    $display("BBS2 $23 penalty...");
    clear_mem();
    test_setup_opcode(8'hBF, 8'h23, 8'h80);  // BBS2 $23,#$80
    mem[16'h0023] = 8'hFF;
    check_state(
        7,            // BBS2 $23,#80
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h11B7,     // exp_pc (3 byte opcode, $1234 + 3 + $80 jump)
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000,  // exp_sr (carry)
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

end
endtask