task test_return_opcodes;
begin
    // RTS
    $display("RTS...");
    clear_mem();
    test_setup_opcode(8'h60, 8'hEA, 8'hEA);  // RTS / NOP / NOP
    mem[16'h1FE] = 8'h22;
    mem[16'h1FF] = 8'h11;
    check_state(
        6,            // RTS
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hFD,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1123,     // exp_pc return
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b0000_0000,  // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );
    // RTI
    $display("RTI...");
    clear_mem();
    test_setup_opcode(8'h40, 8'hEA, 8'hEA);  // RTI / NOP / NOP
    mem[16'h1FD] = 8'hFF;
    mem[16'h1FE] = 8'h22;
    mem[16'h1FF] = 8'h11;
    check_state(
        6,            // RTI
        8'hxx,        // test_A
        8'hxx,        // test_X
        8'hxx,        // test_Y
        8'hFC,        // test_SP
        8'h00,        // test_SR (clear flags)
        16'h1122,     // exp_pc return
        8'hFF,        // exp_sp
        8'h00,        // exp_a
        8'h00,        // exp_x
        8'h00,        // exp_y
        8'b1100_1111, // exp_sr
        16'hxxxx,     // test addr
        8'hxx         // test_mem_val     
    );

end
endtask