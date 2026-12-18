`default_nettype none
`timescale 1ns/1ps

module cpu_65c02(
    input wire clk,

    // Interrupts
    input wire rst_n,               // reset   
    input wire nmi_n,               // non maskable interrupt
    input wire irq_n,               // normal IRQ

    // bus
    output reg [15:0] bus_addr,     // address
    output reg [7:0]  bus_din,      // cpu output to the bus
    input wire [7:0]  bus_dout,     // bus output to the cpu
    output reg        bus_wr_en,    // write enable
    output reg        bus_oe        // output (read) enable
);

    // ISA state
    reg [7:0]  cpu_A;               // accumulator
    reg [7:0]  cpu_X;               // X register
    reg [7:0]  cpu_Y;               // Y register
    reg [7:0]  cpu_SP;              // Stack pointer
    reg [15:0] cpu_PC;              // PC address 
    reg [7:0]  cpu_SR;              // status register

    // FSM state
    reg [2:0]  bus_cycle;           // which cycle of the opcode are we
    reg [7:0]  opcode_l;            // latched opcode
    reg [7:0]  opcode_ea;           // effective opcode (cycle 0 uses bus_dout)
    reg [15:0] opcode_addr;         // addr produced during opcode 
    reg        rhs_done;            // have we fetched the RHS yet
    reg [7:0]  alu_out;             // ALU output for RMW opcodes

    // TODO: per opcode class output "next" nets

    // flags
    localparam
        FLAGS_N = 7,
        FLAGS_V = 6,
        FLAGS_B = 4,
        FLAGS_D = 3,
        FLAGS_I = 2,
        FLAGS_Z = 1,
        FLAGS_C = 0;

    // drive opcode_ea
    always @(*) begin
        opcode_ea = opcode_l;
        if (bus_cycle == 0) begin
            opcode_ea = bus_dout;
        end
    end

    // TODO: drive various opcode ALU outputs here

    // main core
    always @(posedge clk) begin
        bus_cycle <= bus_cycle + 1'b1;
        bus_wr_en <= 1'b0;
        bus_oe    <= 1'b0;

        if (~rst_n) begin
            // we're in reset so we effective start a JMP opcode at $FFFB reading the 
            // abs16 from $FFFC.$FFFD
            opcode_l        <= 8'h4C;             // JMP abs16
            rhs_done        <= 1'b0;
            cpu_SP          <= 8'hFF;             // SP == FF
            // TODO: other flags...
            cpu_SR[FLAGS_D] <= 1'b1;              // Decimal mode is POR default
            cpu_PC          <= 16'hFFFC;          // we already "read" the JMP opcode

            bus_cycle       <= 1;                 // start on cycle 1 of the JMP
            bus_addr        <= 16'hFFFC;          // start bus read of first byte
            bus_oe          <= 1'b1;
        end else begin
            // main core execution
            if (bus_cycle == 0) begin
                opcode_l <= bus_dout;             // latch the opcode
            end

            case (opcode_ea)
                8'h4C: begin // JMP abs16
                    rhs_abs16();
                    if (rhs_done) begin
                        // fetch from new address
                        bus_cycle <= 0;
                        rhs_done  <= 0;
                        bus_addr  <= {bus_dout, opcode_addr[7:0]}; // new PC
                        bus_oe    <= 1'b1;
                        // setup new PC 
                        cpu_PC    <= {bus_dout, opcode_addr[7:0]}; // new PC
                    end
                end
            endcase
        end            
    end

    // produce a 16-bit absolute following the opcode byte made up of the nets
    // {bus_dout, opcode_addr[7:0]}
    task rhs_abs16;
    begin
        case (bus_cycle)
            0: begin
                bus_addr         <= cpu_PC + 1'b1; // PC points to the opcode byte
                bus_oe           <= 1'b1;
                cpu_PC           <= cpu_PC + 1'b1;
            end
            1: begin
                cpu_PC           <= cpu_PC + 1'b1;
                opcode_addr[7:0] <= bus_dout;
                bus_addr         <= bus_addr + 1'b1;
                bus_oe           <= 1'b1;
                rhs_done         <= 1'b1;
            end
        endcase
    end
    endtask

    // fetch the next opcode (advances PC as well)
    task fetch_next;
    begin
        bus_addr  <= cpu_PC + 1'b1;
        bus_oe    <= 1'b1;
        bus_cycle <= 0;
        rhs_done  <= 1'b0;
        cpu_PC    <= cpu_PC + 1'b1;
    end
    endtask
endmodule