// common RHS tasks
    // produce RHS for 8-bit imm
    task rhs_imm;
    begin
        case (bus_cycle)
            0: begin // fetch imm
                bus_addr <= cpu_PC + 1'b1;
                bus_oe   <= 1'b1;
                cpu_PC   <= cpu_PC + 1'b1;
                rhs_done <= 1'b1;
            end
        endcase
    end
    endtask

    // produce RHS for $zp
        task addr_zp;
        begin
            case (bus_cycle)
                0: begin // fetch ZP offset
                    bus_addr    <= cpu_PC + 1'b1;          // read ZP address
                    bus_oe      <= 1'b1;
                    cpu_PC      <= cpu_PC + 1'b1;          // advance PC
                    addr_done   <= 1'b1;
                    addr_type   <= 0; // type 0 the address is {8'h00, bus_dout}
                end
            endcase
        end
        endtask
        task rhs_zp;
        begin
            addr_zp();
            case (bus_cycle)
                1: begin // fetch ZP byte
                    bus_addr    <= {8'h00, bus_dout};
                    opcode_addr <= {8'h00, bus_dout};
                    bus_oe      <= 1'b1;
                    rhs_done    <= 1'b1;
                end
            endcase
        end
        endtask

    // produces RHS for $zp,X
        task addr_zpx;
        begin
            case (bus_cycle)
                0: begin // fetch ZP offset
                    bus_addr          <= cpu_PC + 1'b1;          // read ZP address
                    bus_oe            <= 1'b1;
                    cpu_PC            <= cpu_PC + 1'b1;          // advance PC 
                end
                // address gen cycle to be accurate
                1: begin
                    // latch (zp)+X
                    opcode_addr[15:8] <= 8'h00;
                    opcode_addr[7:0]  <= bus_dout + cpu_X;
                    addr_done         <= 1'b1;
                    addr_type         <= 1; // type 1 the address is opcode_addr
                end
            endcase
        end
        endtask
        task rhs_zpx;
        begin
            addr_zpx();
            case (bus_cycle)
                2: begin // fetch ZP+x byte
                    bus_addr          <= {8'h00, opcode_addr[7:0]};
                    opcode_addr       <= {8'h00, opcode_addr[7:0]};
                    bus_oe            <= 1'b1;
                    rhs_done          <= 1'b1;
                end
            endcase
        end
        endtask

    // produces RHS for $zp,Y
        task addr_zpy;
        begin
            case (bus_cycle)
                0: begin // fetch ZP offset
                    bus_addr          <= cpu_PC + 1'b1;          // read ZP address
                    bus_oe            <= 1'b1;
                    cpu_PC            <= cpu_PC + 1'b1;          // advance PC 
                end
                // address gen cycle to be accurate
                1: begin
                    // latch (zp)+X
                    opcode_addr[15:8] <= 8'h00;
                    opcode_addr[7:0]  <= bus_dout + cpu_Y;
                    addr_done         <= 1'b1; 
                    addr_type         <= 1;
                end
            endcase
        end
        endtask
        task rhs_zpy;
        begin
            addr_zpy();
            case (bus_cycle)
                2: begin // fetch ZP+y byte
                    bus_addr          <= {8'h00, opcode_addr[7:0]};
                    opcode_addr       <= {8'h00, opcode_addr[7:0]};
                    bus_oe            <= 1'b1;
                    rhs_done          <= 1'b1;
                end
            endcase
        end
        endtask

    // produce RHS for indirect via ZP ($zp)
    // this loads a 16-bit pointer in ZP at the IMM following opcode address then loads it
        task addr_zp_ind;
        begin
            case (bus_cycle)
                0: begin // fetch ZP offset
                    bus_addr          <= cpu_PC + 1'b1;          // read ZP address
                    bus_oe            <= 1'b1;
                    cpu_PC            <= cpu_PC + 1'b1;          // advance PC 
                end
                1: begin // fetch lo byte
                    bus_addr          <= {8'h00, bus_dout};      // read ZP indirectly from pointer
                    bus_oe            <= 1'b1;
                end
                2: begin // fetch hi byte
                    opcode_addr[15:8] <= 8'h00;
                    opcode_addr[7:0]  <= bus_dout;                    // save lo byte
                    bus_addr          <= (bus_addr + 1'b1) & 8'hFF;   // advance to hi byte
                    bus_oe            <= 1'b1;
                    addr_done         <= 1'b1; 
                    addr_type         <= 2; // type 2, the address is {bus_dout, opcode_addr[7:0]}
                end
            endcase
        end
        endtask

        task rhs_zp_ind;
        begin
            addr_zp_ind();
            case (bus_cycle)
                3: begin // now fetch rhs
                    bus_addr          <= {bus_dout, opcode_addr[7:0]};
                    opcode_addr       <= {bus_dout, opcode_addr[7:0]};
                    bus_oe            <= 1'b1;
                    rhs_done          <= 1'b1;
                end
            endcase
        end
        endtask

    // produce a 8-bit value from 16-bit abs address
        task addr_abs16;
        begin
            case (bus_cycle)
                0: begin
                    bus_addr          <= cpu_PC + 1'b1;      // PC points to the opcode byte
                    bus_oe            <= 1'b1;
                    cpu_PC            <= cpu_PC + 1'b1;
                end
                1: begin
                    bus_addr          <= bus_addr + 1'b1;
                    bus_oe            <= 1'b1;
                    cpu_PC            <= cpu_PC + 1'b1;
                    opcode_addr[15:8] <= 0;
                    opcode_addr[7:0]  <= bus_dout;           // latch the lower byte of the abs16
                    addr_done         <= 1'b1;
                    addr_type         <= 2;
                end
            endcase
        end
        endtask

        task rhs_abs16;
        begin
            addr_abs16();
            case (bus_cycle)
                2: begin
                    bus_addr          <= {bus_dout, opcode_addr[7:0]};
                    opcode_addr       <= {bus_dout, opcode_addr[7:0]};
                    bus_oe            <= 1'b1;
                    rhs_done          <= 1'b1;               // bus_dout is the rhs next
                end
            endcase
        end
        endtask

    // produce a 8-bit value from 16-bit abs,X address
    // if abs + X crosses a page (256 byte) boundary we need to consume an
    // extra cycle
        task addr_absx;
        begin
            case (bus_cycle)
                0: begin
                    bus_addr          <= cpu_PC + 1'b1;      // PC points to the opcode byte
                    bus_oe            <= 1'b1;
                    cpu_PC            <= cpu_PC + 1'b1;
                end
                1: begin
                    bus_addr          <= bus_addr + 1'b1;
                    bus_oe            <= 1'b1;
                    cpu_PC            <= cpu_PC + 1'b1;
                    opcode_addr[15:9] <= 0;
                    opcode_addr[8:0]  <= bus_dout + cpu_X;   // latch the lower byte of the abs16
                    addr_done         <= 1'b1;
                    addr_type         <= 3;                  // type 3 the address is {7'b0, opcode_addr[8:0]} + {bus_dout, 8'h00}
                end
            endcase
        end
        endtask

        task rhs_absx;
        input penalty;
        begin
            addr_absx();
            case (bus_cycle)
                2: begin
                    bus_addr          <= {7'b0, opcode_addr[8:0]} + {bus_dout, 8'h00};
                    opcode_addr       <= {7'b0, opcode_addr[8:0]} + {bus_dout, 8'h00};
                    if (~penalty || ({1'b0, opcode_addr[7:0]} + cpu_X) < 9'd256) begin
                        bus_oe        <= 1'b1;
                        rhs_done      <= 1'b1;               // bus_dout is the rhs next
                    end
                end
                3: begin                                     // 1 cycle penalty for crossing page
                    bus_oe            <= 1'b1;
                    rhs_done          <= 1'b1;               // bus_dout is the rhs next
                end
            endcase
        end
        endtask

    // produce a 8-bit value from 16-bit abs,Y address
    // if abs + Y crosses a page (256 byte) boundary we need to consume an
    // extra cycle
        task addr_absy;
        begin
            case (bus_cycle)
                0: begin
                    bus_addr          <= cpu_PC + 1'b1;      // PC points to the opcode byte
                    bus_oe            <= 1'b1;
                    cpu_PC            <= cpu_PC + 1'b1;
                end
                1: begin
                    bus_addr          <= bus_addr + 1'b1;
                    bus_oe            <= 1'b1;
                    cpu_PC            <= cpu_PC + 1'b1;
                    opcode_addr[15:9] <= 0;
                    opcode_addr[8:0]  <= bus_dout + cpu_Y;   // latch the lower byte of the abs16
                    addr_done         <= 1'b1;
                    addr_type         <= 3;
                end
            endcase
        end
        endtask

        task rhs_absy;
        input penalty;
        begin
            addr_absy();
            case (bus_cycle)
                2: begin
                    bus_addr          <= {7'b0, opcode_addr[8:0]} + {bus_dout, 8'h00};
                    opcode_addr       <= {7'b0, opcode_addr[8:0]} + {bus_dout, 8'h00};
                    if (~penalty || ({1'b0, opcode_addr[7:0]} + cpu_Y) < 9'd256) begin
                        bus_oe        <= 1'b1;
                        rhs_done      <= 1'b1;               // bus_dout is the rhs next
                    end
                end
                3: begin                                     // 1 cycle penalty for crossing page
                    bus_oe            <= 1'b1;
                    rhs_done          <= 1'b1;               // bus_dout is the rhs next
                end
            endcase
        end
        endtask

    // produce RHS for ($oper,X) addressing
//	cpu6502_count(6);
//	return cache_read_word((cache_read_byte(cpu6502.regPC++) + cpu6502.regX) & 0xFF);
        task addr_indx;
        begin
            case (bus_cycle)
            0: begin // read $oper
                bus_addr    <= cpu_PC + 1'b1;
                bus_oe      <= 1'b1;
                cpu_PC      <= cpu_PC + 1'b1;
            end
            1: begin // read lo byte of 16-bit at $oper + X from ZP
                bus_addr    <= (bus_dout + cpu_X) & 8'hFF;
                bus_oe      <= 1'b1;
            end
            2: begin // read hi byte and latch lo byte
                opcode_addr <= {8'h00, bus_dout};
                bus_addr    <= (bus_addr + 1'b1) & 8'hFF;
                bus_oe      <= 1'b1;
                addr_done   <= 1'b1;
                addr_type   <= 2;
            end
            endcase
        end
        endtask

        task rhs_indx;
        begin
            addr_indx();
            case (bus_cycle)
            3: begin // latch address
                bus_addr    <= {bus_dout, opcode_addr[7:0]};
                opcode_addr <= {bus_dout, opcode_addr[7:0]};
            end
            4: begin // now read from 16-bit pointer
                bus_oe      <= 1'b1;
                rhs_done    <= 1'b1;
            end
            endcase
        end
        endtask

    // produce RHS for ($oper),Y addressing
        task addr_indy;
        begin
            case (bus_cycle)
                0: begin
                    bus_addr          <= cpu_PC + 1'b1;      // load ZP address
                    bus_oe            <= 1'b1;
                    cpu_PC            <= cpu_PC + 1'b1;
                end
                1: begin
                    bus_addr          <= {8'h00, bus_dout};  // start load lo byte of address
                    bus_oe            <= 1'b1;
                    opcode_addr[15:8] <= 8'h00;
                    opcode_addr[7:0]  <= bus_dout + 1'b1;    // latch hi byte address
                end
                2: begin
                    bus_addr          <= opcode_addr;        // load hi byte
                    bus_oe            <= 1'b1; 
                    opcode_addr[8:0]  <= bus_dout + cpu_Y;   // latch lo byte
                    addr_done         <= 1'b1;
                    addr_type         <= 3;
                end
            endcase
        end
        endtask

        task rhs_indy;
        begin
            addr_indy();
            case (bus_cycle)
                3: begin
                    bus_addr          <= {7'b0, opcode_addr[8:0]} + {bus_dout, 8'h00};
                    opcode_addr       <= {7'b0, opcode_addr[8:0]} + {bus_dout, 8'h00};
                    if ((opcode_addr[8:0]) < 9'd256) begin
                        // no penalty
                        bus_oe        <= 1'b1;
                        rhs_done      <= 1'b1;
                    end
                end
                4: begin
                    bus_oe            <= 1'b1;
                    rhs_done          <= 1'b1;
                end
            endcase
        end
        endtask

    // produce a 16-bit absolute following the opcode byte made up of the nets
    // {bus_dout, opcode_addr[7:0]}
    task rhs_jmp16;
    begin
        case (bus_cycle)
            0: begin
                bus_addr          <= cpu_PC + 1'b1;      // PC points to the opcode byte
                bus_oe            <= 1'b1;
                cpu_PC            <= cpu_PC + 1'b1;
            end
            1: begin
                bus_addr          <= bus_addr + 1'b1;
                bus_oe            <= 1'b1;
                cpu_PC            <= cpu_PC + 1'b1;
                opcode_addr[15:8] <= 0;
                opcode_addr[7:0]  <= bus_dout;           // latch the lower byte of the abs16
                rhs_done          <= 1'b1;               // next cycle we have the abs16 value
            end
        endcase
    end
    endtask
