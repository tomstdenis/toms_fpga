    // interrupt handler
    task int_handler;
    begin
        // we're in the middle of fetching an IRQ vector
        irq_cycle <= irq_cycle + 1'b1;
        case (irq_cycle)
        0: begin // PC to push on stack
            opcode_addr     <= cpu_PC;
            int_is_irq      <= ~nmi_pending;  // nmi being high means we got here on ~irq_n
            nmi_pending     <= 1'b0;
        end
        1: begin // put hi PC on stack
            bus_din         <= opcode_addr[15:8];
            bus_wr_en       <= 1'b1;
            bus_addr        <= {8'h01, cpu_SP};
            ncpu_SP         <= cpu_SP - 1'b1;
        end
        2: begin // put lo PC on stack
            bus_din         <= opcode_addr[7:0];
            bus_wr_en       <= 1'b1;
            bus_addr        <=  {8'h01, cpu_SP};
            ncpu_SP         <= cpu_SP - 1'b1;
        end
        3: begin // put SR on the stack
            bus_din         <= (cpu_SR | 8'h20) & ~(1<<FLAGS_B);
            bus_wr_en       <= 1'b1;
            bus_addr        <= {8'h01, cpu_SP};
            ncpu_SP          <= cpu_SP - 1'b1;
            ncpu_SR[FLAGS_I] <= 1'b1; // disable IRQs
            ncpu_SR[FLAGS_D] <= 1'b0; // IRQ should clear D flag
        end
        4: begin // fetch lo byte of vector
            bus_addr        <= int_is_irq ? IRQ_VECTOR : NMI_VECTOR;
            bus_oe          <= 1'b1;
        end
        5: begin // latch lo byte, fetch hi
            bus_addr        <= bus_addr + 1'b1;
            bus_oe          <= 1'b1;
            opcode_addr     <= {8'h00, bus_dout};
        end
        6: begin // latch hi byte
            bus_addr        <= {bus_dout, opcode_addr[7:0]};
            bus_oe          <= 1'b1;
            ncpu_PC         <= {bus_dout, opcode_addr[7:0]};
            irq_cycle       <= 0;
            bus_cycle       <= 0;
        end
        endcase
    end
    endtask
