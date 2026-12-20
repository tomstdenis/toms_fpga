task test_rmb_smb_opcodes;
    integer bit_idx;
    reg [7:0] exp_byte;
begin
// **** WDC 65C02 RMB0..7 ($07,$17,$27,$37,$47,$57,$67,$77) & SMB0..7 ($87,$97,$A7,$B7,$C7,$D7,$E7,$F7) ****

    // RMB0..RMB7: clear bit n in zero-page byte, leave other bits & flags untouched
    for (bit_idx = 0; bit_idx < 8; bit_idx = bit_idx + 1) begin
        exp_byte = 8'hFF & ~(8'h01 << bit_idx);
        $display("RMB%0d $11, clearing bit %0d ($FF -> %02h)...", bit_idx, bit_idx, exp_byte);
        clear_mem();
        mem[16'h0011] = 8'hFF;
        test_setup_opcode(8'h07 + (bit_idx << 4), 8'h11, 8'hEA);
        check_state(
            5,            // adjust if your RMB/SMB RMW sequence is 4 or 6 cycles
            8'hA5,        // test_A (must remain untouched)
            8'h11,        // test_X
            8'h22,        // test_Y
            8'hFF,        // test_SP
            8'b0100_0101, // test_SR (V, I, C set; must remain untouched)
            16'h1236,     // exp_pc (2-byte opcode, $1234 + 2)
            8'hFF,        // exp_sp
            8'hA5,        // exp_a
            8'h11,        // exp_x
            8'h22,        // exp_y
            8'b0100_0101, // exp_sr
            16'h0011,     // test_addr
            exp_byte      // test_mem_val
        );
    end

    // SMB0..SMB7: set bit n in zero-page byte, leave other bits & flags untouched
    for (bit_idx = 0; bit_idx < 8; bit_idx = bit_idx + 1) begin
        exp_byte = 8'h01 << bit_idx;
        $display("SMB%0d $11, setting bit %0d ($00 -> %02h)...", bit_idx, bit_idx, exp_byte);
        clear_mem();
        mem[16'h0011] = 8'h00;
        test_setup_opcode(8'h87 + (bit_idx << 4), 8'h11, 8'hEA);
        check_state(
            5,            // adjust if your RMB/SMB RMW sequence is 4 or 6 cycles
            8'hA5,        // test_A
            8'h11,        // test_X
            8'h22,        // test_Y
            8'hFF,        // test_SP
            8'b0100_0101, // test_SR
            16'h1236,     // exp_pc
            8'hFF,        // exp_sp
            8'hA5,        // exp_a
            8'h11,        // exp_x
            8'h22,        // exp_y
            8'b0100_0101, // exp_sr
            16'h0011,     // test_addr
            exp_byte      // test_mem_val
        );
    end
end
endtask