task test_trb_tsb_opcodes;
begin
// **** WDC 65C02 TRB ($14, $1C) & TSB ($04, $0C) ****

    // TRB $zp - $14: A=$0F, M=$1F -> M becomes $10, Z=0 (A & M = $0F)
    $display("TRB $11, clearing A bits in $1F (Z=0)...");
    clear_mem();
    mem[16'h0011] = 8'h1F;
    test_setup_opcode(8'h14, 8'h11, 8'hEA);
    check_state(
        5,            // adjust if your RMW cycle count differs
        8'h0F,        // test_A
        8'h11,
        8'h22,
        8'hFF,
        8'b0100_0000, // V set, Z clear (must preserve V and N)
        16'h1236,
        8'hFF,
        8'h0F,
        8'h11,
        8'h22,
        8'b0100_0000, // Z stays 0, V preserved
        16'h0011,
        8'h10         // ~A & M = $10
    );

    // TRB $oper - $1C: A=$0F, M=$F0 -> M becomes $F0, Z=1 (A & M = $00)
    $display("TRB $3344, clearing A bits in $F0 (Z=1)...");
    clear_mem();
    mem[16'h3344] = 8'hF0;
    test_setup_opcode(8'h1C, 8'h44, 8'h33);
    check_state(
        6,            // adjust if your abs RMW cycle count differs
        8'h0F,
        8'h11,
        8'h22,
        8'hFF,
        8'b1000_0000, // N set, Z clear
        16'h1237,
        8'hFF,
        8'h0F,
        8'h11,
        8'h22,
        8'b1000_0010, // Z=1, N preserved
        16'h3344,
        8'hF0
    );

    // TSB $zp - $04: A=$0F, M=$10 -> M becomes $1F, Z=1 (A & M = $00)
    $display("TSB $11, setting A bits in $10 (Z=1)...");
    clear_mem();
    mem[16'h0011] = 8'h10;
    test_setup_opcode(8'h04, 8'h11, 8'hEA);
    check_state(
        5,
        8'h0F,
        8'h11,
        8'h22,
        8'hFF,
        8'b0000_0000,
        16'h1236,
        8'hFF,
        8'h0F,
        8'h11,
        8'h22,
        8'b0000_0010, // Z=1
        16'h0011,
        8'h1F         // A | M = $1F
    );

    // TSB $oper - $0C: A=$0F, M=$01 -> M becomes $0F, Z=0 (A & M = $01)
    $display("TSB $3344, setting A bits in $01 (Z=0)...");
    clear_mem();
    mem[16'h3344] = 8'h01;
    test_setup_opcode(8'h0C, 8'h44, 8'h33);
    check_state(
        6,
        8'h0F,
        8'h11,
        8'h22,
        8'hFF,
        8'b0000_0010, // Z pre-set to confirm it clears
        16'h1237,
        8'hFF,
        8'h0F,
        8'h11,
        8'h22,
        8'b0000_0000, // Z=0
        16'h3344,
        8'h0F
    );
end
endtask