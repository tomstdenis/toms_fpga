    task remaining_opcodes;
    begin
        case (opcode_l) // opcode is latched by time phase is true
        // **** Tom's Custom Instructions ****
        8'h03: begin // MUL $zp, {X, A} <= A * $zp, sets NZ
            if (CPU65C02_TCI) begin
                rhs_zp();
                if (rhs_done) begin
                    mul_cycle <= mul_cycle + 1'b1;
                    case (mul_cycle)
                    0: begin
                        tci_mul_tmp      <= cpu_A * bus_dout;
                        ncpu_SR[FLAGS_Z] <= (cpu_A == 0 || bus_dout == 0) ? 1'b1 : 1'b0;
                    end
                    1: begin
                        {ncpu_X, ncpu_A} <= tci_mul_tmp;
                        ncpu_SR[FLAGS_N] <= tci_mul_tmp[15];
                        mul_cycle        <= 0;
                        fetch_next();
                    end
                    endcase
                end
            end else begin
                fetch_next();
            end
        end
        8'h13: begin // MAC $zp, {X,Y} <= {X,Y} + A * $zp, sets NZC
            if (CPU65C02_TCI) begin
                rhs_zp();
                if (rhs_done) begin
                    mul_cycle <= mul_cycle + 1'b1;
                    case (mul_cycle)
                    0: begin
                        tci_mul_tmp      <= cpu_A * bus_dout;
                    end
                    1: begin
                        {ncpu_SR[FLAGS_C], ncpu_X, ncpu_Y}  <= {cpu_X, cpu_Y} + tci_mul_tmp;
                    end
                    2: begin
                        ncpu_SR[FLAGS_N] <= cpu_X[7];
                        ncpu_SR[FLAGS_Z] <= {cpu_X,cpu_Y} == 0 ? 1'b1 : 1'b0;
                        mul_cycle        <= 0;
                        fetch_next();
                    end
                    endcase
                end
            end else begin
                fetch_next();
            end
        end

        // **** ASL opcodes ****
            8'h0A: begin rhs_done <= 1'b1; retire_asl(); end // ASL A

        // **** BRK ****
            8'h00: begin retire_brk(); end // BRK

            8'h18: begin // CLC
                ncpu_SR[FLAGS_C] <= 1'b0;
                if (bus_cycle == 1) begin
                    fetch_next();
                end
            end
            8'hD8: begin // CLD
                ncpu_SR[FLAGS_D] <= 1'b0;
                if (bus_cycle == 1) begin
                    fetch_next();
                end
            end
            8'h58: begin // CLI
                ncpu_SR[FLAGS_I] <= 1'b0;
                if (bus_cycle == 1) begin
                    fetch_next();
                end
            end
            8'hB8: begin // CLV
                ncpu_SR[FLAGS_V] <= 1'b0;
                if (bus_cycle == 1) begin
                    fetch_next();
                end
            end

        // *** JUMPS ***
            8'h4C: begin // JMP abs16
                rhs_jmp16();
                if (rhs_done) begin
                    // fetch from new address
                    bus_cycle <= 0;
                    rhs_done  <= 0;
                    bus_addr  <= {bus_dout, opcode_addr[7:0]}; // new PC
                    bus_oe    <= 1'b1;
                    // setup new PC 
                    ncpu_PC    <= {bus_dout, opcode_addr[7:0]}; // new PC
                end
            end
            8'h20: begin addr_abs16(); retire_jsr(); end // JSR $oper

        // *** LSR ***
            8'h4A: begin rhs_done <= 1'b1; retire_lsr(); end // LSR A

        // *** NOP ***
            8'hEA: begin
                if (bus_cycle == 1) begin
                    fetch_next();
                end
            end

        // *** ROL/ROR ***
            8'h2A: begin rhs_done <= 1'b1; retire_asl(); end   // ROL A (uses ASL retire)
            8'h6A: begin rhs_done <= 1'b1; retire_lsr(); end   // ROR A

        // *** RTS/RTI ***
            8'h40: begin retire_rti(); end // RTI
            8'h60: begin retire_rts(); end // RTS

        // **** FLAGS SET ****
            8'h38: begin ncpu_SR[FLAGS_C] <= 1; if (bus_cycle == 1) begin fetch_next(); end; end
            8'hF8: begin ncpu_SR[FLAGS_D] <= 1; if (bus_cycle == 1) begin fetch_next(); end; end
            8'h78: begin ncpu_SR[FLAGS_I] <= 1; if (bus_cycle == 1) begin fetch_next(); end; end

        // *** TRANSFERS ***
            8'hAA: begin ncpu_X <= cpu_A;  retire_transfer(1, cpu_A); end // TAX
            8'hA8: begin ncpu_Y <= cpu_A;  retire_transfer(1, cpu_A); end // TAY
            8'hBA: begin ncpu_X <= cpu_SP; retire_transfer(1, cpu_SP); end // TSX
            8'h8A: begin ncpu_A <= cpu_X;  retire_transfer(1, cpu_X); end // TXA
            8'h9A: begin ncpu_SP <= cpu_X; retire_transfer(0, cpu_X); end // TXS
            8'h98: begin ncpu_A <= cpu_Y;  retire_transfer(1, cpu_Y); end // TYA

            default: begin
                if (decoder_vector == 32'h0000_0000) begin
                    fetch_next();                // default is just jump to the next byte
                end
            end
        endcase
    end
    endtask
