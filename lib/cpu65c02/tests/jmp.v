task test_jmp_opcodes;
begin
    $display("JMP ($oper,X)...");
    clear_mem();
    test_setup_opcode(8'h7C, 8'h44, 8'h33);  // JMP ($3344,X)
    mem[16'h3344 + 16'h11] = 8'h22; // load ZP data
    mem[16'h3344 + 16'h12] = 8'h55; // load ZP data JMP to $5522
    check_state(
        6,            // JMP ($oper,X) takes 6 cycles
        8'hxx,        // test_A
        8'h11,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h5522,     // exp_pc
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h11,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("JMP ($oper)...");
    clear_mem();
    test_setup_opcode(8'h6C, 8'h44, 8'h33);  // JMP ($3344)
    mem[16'h3344] = 8'h22; // load ZP data
    mem[16'h3345] = 8'h55; // load ZP data JMP to $5522
    check_state(
        6,            // JMP ($oper) takes 6 cycles (I think the ref I have is confusing...)
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h5522,     // exp_pc
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("JMP #oper...");
    clear_mem();
    test_setup_opcode(8'h4C, 8'h22, 8'h55);  // JMP $5522
    check_state(
        3,            // JMP #oper takes 3 cycles
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h5522,     // exp_pc
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

    $display("JSR #oper...");
    clear_mem();
    test_setup_opcode(8'h20, 8'h22, 8'h55);  // JSR $5522
    check_state(
        6,            // JSR #oper takes 6 cycles
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hxx,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h5522,     // exp_pc
        8'hFD,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000, // exp_sr
        16'h01FF,     // test addr (hi byte of return)
        8'h12         // test_mem_val     
    );
    // check lo byte of return addr which is $1234 + 1
    if (mem[16'h01FE] != 8'h35) begin
        $display("FAIL: Lo byte of return address is not correct: got %h exp 35", mem[16'h01FE]);
        $fatal;
    end
end
endtask