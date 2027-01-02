// version of the 65C02 that operates on a 2x clock
// to benefit from a ROM table that reduces the
// area of the original design (at least in theory)
//
// Requires memory that is on a clock that is 90deg
// out of phase with clk.  

`default_nettype none
`timescale 1ns/1ps

module cpu_65c02
#(
    parameter CPU65C02_BCD  = 1'b1,         // support BCD math
    parameter CPU65C02_TCI  = 1'b0,         // support Tom's Custom Instructions
    parameter RESET_VECTOR  = 16'hFFFC,     // default RESET vector
    parameter IRQ_VECTOR    = 16'hFFFE,     // default IRQ vector
    parameter NMI_VECTOR    = 16'hFFFA      // default NMI vector
)
(
    input wire clk,

    input wire rdy,                 // When rdy==0 the CPU sits in phase==0
                                    // asserting rdy==0 should be done when phase==1
    output reg phase,               // used to determine which phase we're in the
                                    // 65C02 FSM advances on odd phase, even
                                    // phases in bus_cycle==0 are used to latch the opcode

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

    // ISA next state, on phase=0 this is committed to the main state
    reg [7:0]  ncpu_A;               // accumulator
    reg [7:0]  ncpu_X;               // X register
    reg [7:0]  ncpu_Y;               // Y register
    reg [7:0]  ncpu_SP;              // Stack pointer
    reg [15:0] ncpu_PC;              // PC address 
    reg [7:0]  ncpu_SR;              // status register

    // FSM state
    reg [2:0]  bus_cycle;           // which cycle of the opcode are we
    reg [7:0]  opcode_l;            // latched opcode
    reg [15:0] opcode_addr;         // addr produced during opcode
    reg        addr_done;           // full 8 or 16 bit address is now available
                                    // for 16-bit addressing you need to add {bus_dout, 8'h00} to
                                    // opcode_addr[15:0]
    reg [1:0]  addr_type;
    reg [15:0] bus_effaddr;

    reg        rhs_done;            // have we fetched the RHS yet
    reg [1:0]  asl_rmw_cycle;
    reg [1:0]  incdec_rmw_cycle;
    reg [1:0]  ijmp_rmw_cycle;
    reg [1:0]  jsr_rmw_cycle;
    reg [1:0]  lsr_rmw_cycle;
    reg [1:0]  rol_rmw_cycle;
    reg [1:0]  ror_rmw_cycle;
    reg [1:0]  store_rmw_cycle;
    reg [1:0]  trbtsb_rmw_cycle;
    reg [2:0]  irq_cycle;

    //Per opcode class output "next" nets
    reg [7:0]  alu_adc_out;         // A output
    reg [7:0]  alu_adc_flags;       // SR output
    reg [7:0]  alu_sbc_out;         // A output
    reg [7:0]  alu_sbc_flags;       // SR output
    reg [7:0]  alu_and_out;         // A output
    reg [7:0]  alu_and_flags;       // SR output
    reg [7:0]  alu_eor_out;         // A output
    reg [7:0]  alu_eor_flags;       // SR output
    reg [7:0]  alu_or_out;          // A output
    reg [7:0]  alu_or_flags;        // SR output
    reg [7:0]  alu_asl_out;         // A output
    reg [7:0]  alu_asl_flags;       // SR output
    reg [7:0]  alu_bit_flags;       // SR output
    reg [7:0]  alu_lsr_out;         // A output
    reg [7:0]  alu_lsr_flags;       // SR output
    reg [4:0]  bcd_lo;
    reg [4:0]  bcd_hi;
    reg        borrow_in;
    reg        borrow_out;

    reg [8:0]  alu_tmp;
    reg [7:0]  bbr_tmp;
    reg [7:0]  cmp_tmp;
    reg [7:0]  incdec_tmp;
    reg        branch_taken;

    // flags
    localparam
        FLAGS_N = 7,
        FLAGS_V = 6,
        FLAGS_B = 4,
        FLAGS_D = 3,
        FLAGS_I = 2,
        FLAGS_Z = 1,
        FLAGS_C = 0;

    // decoder vector
    reg [31:0] decoder_rom[0:255];
    reg [31:0] decoder_vector;
    reg [7:0]  decoder_addr;
    reg [2:0]  decoder_op3;

`include "cpu65c02/65c02_x2_rom.vh"
`include "cpu65c02/65c02_x2_bits.vh"

    always @(posedge clk) begin
        if (~phase && bus_cycle == 0) begin
            decoder_addr <= bus_dout;
        end
        if (~rst_n) begin
            decoder_addr <= 8'h4C; // JMP opcode
        end
    end

    always @(*) begin
        decoder_vector = decoder_rom[decoder_addr];
        decoder_op3    = decoder_vector[31:29];
    end

    // **** ALU *****
    always @(*) begin
        // effaddr
// type 0 the address is {8'h00, bus_dout}
// type 1 the address is opcode_addr
// type 2, the address is {bus_dout, opcode_addr[7:0]}
// type 3 the address is {7'b0, opcode_addr[8:0]} + {bus_dout, 8'h00}
        case (addr_type)
        0: bus_effaddr = {8'h00, bus_dout};
        1: bus_effaddr = opcode_addr;
        2: bus_effaddr = {bus_dout, opcode_addr[7:0]};
        3: bus_effaddr = {bus_dout + opcode_addr[8], opcode_addr[7:0]};
        endcase

        // ADC
        alu_tmp = {1'b0, cpu_A} + (decoder_vector[`DECODER_RETIRE_ADC] ? bus_dout : {1'b0, ~bus_dout}) + {8'b0, cpu_SR[FLAGS_C]};
        if (CPU65C02_BCD & cpu_SR[FLAGS_D]) begin
            // handle BCD math...
            alu_tmp = cpu_A[3:0] + bus_dout[3:0] + cpu_SR[FLAGS_C];
            if (alu_tmp > 9) begin
                alu_adc_out[3:0] = alu_tmp - 5'd10;
                alu_tmp[0]       = 1;
            end else begin
                alu_adc_out[3:0] = alu_tmp;
                alu_tmp[0]       = 0;
            end
            alu_tmp       = cpu_A[7:4] + bus_dout[7:4] + alu_tmp[0];
            alu_adc_flags = cpu_SR; // copy all by default
            if (alu_tmp > 9) begin
                alu_adc_out[7:4]       = alu_tmp - 5'd10;
                alu_adc_flags[FLAGS_C] = 1'b1;
            end else begin
                alu_adc_out[7:4]       = alu_tmp;
                alu_adc_flags[FLAGS_C] = 1'b0;
            end
            // set NZ
            alu_adc_flags[FLAGS_N] = alu_tmp[7];
            alu_adc_flags[FLAGS_Z] = (alu_tmp[7:0] == 0) ? 1'b1 : 1'b0;
        end else begin
            // normal math for real people...
//            alu_tmp                = cpu_A + bus_dout + cpu_SR[FLAGS_C];
            alu_adc_out            = alu_tmp[7:0];
            alu_adc_flags          = cpu_SR; // copy all by default
            // TODO: we can probably common the flags settings between various opcode classes
            alu_adc_flags[FLAGS_C] = alu_tmp[8];
            alu_adc_flags[FLAGS_N] = alu_tmp[7];
            alu_adc_flags[FLAGS_Z] = (alu_tmp[7:0] == 0) ? 1'b1 : 1'b0;
            alu_adc_flags[FLAGS_V] = (cpu_A[7] ^ bus_dout[7] ^ 1) & (cpu_A[7] ^ alu_adc_out[7]);
        end

        // SBC
        alu_sbc_flags = cpu_SR;
        borrow_in     = 0;
        borrow_out    = 0;
        bcd_hi        = 0;
        bcd_lo        = 0;
        if (CPU65C02_BCD & cpu_SR[FLAGS_D]) begin
            // 65C02 decimal SBC: borrow is ~C (1 = borrow, 0 = no borrow)
            borrow_in = ~cpu_SR[FLAGS_C];
            bcd_lo    = {1'b0, cpu_A[3:0]} - {1'b0, bus_dout[3:0]} - {4'b0, borrow_in};
            if (bcd_lo[4]) begin
                bcd_lo = bcd_lo - 5'd6;
            end

            bcd_hi = {1'b0, cpu_A[7:4]} - {1'b0, bus_dout[7:4]} - {4'b0, bcd_lo[4]};
            if (bcd_hi[4]) begin
                bcd_hi     = bcd_hi - 5'd6;
                borrow_out = 1'b1;
            end else begin
                borrow_out = 1'b0;
            end

            alu_sbc_out            = {bcd_hi[3:0], bcd_lo[3:0]};
            alu_sbc_flags[FLAGS_C] = ~borrow_out;
            alu_sbc_flags[FLAGS_N] = alu_sbc_out[7];
            alu_sbc_flags[FLAGS_Z] = (alu_sbc_out == 8'h00) ? 1'b1 : 1'b0;
            // Note: 65C02 decimal V is officially undefined/quirky; leaving it
            // matches your current ADC BCD block's restraint.
        end else begin
            // Binary SBC: A - M - (1 - C) == A + ~M + C
//            alu_tmp                = {1'b0, cpu_A} + {1'b0, ~bus_dout} + {8'b0, cpu_SR[FLAGS_C]};
            alu_sbc_out            = alu_tmp[7:0];
            alu_sbc_flags[FLAGS_C] = alu_tmp[8]; // 1 = no borrow, 0 = borrow
            alu_sbc_flags[FLAGS_N] = alu_sbc_out[7];
            alu_sbc_flags[FLAGS_Z] = (alu_sbc_out == 8'h00) ? 1'b1 : 1'b0;
            alu_sbc_flags[FLAGS_V] = (cpu_A[7] ^ bus_dout[7]) & (cpu_A[7] ^ alu_sbc_out[7]);
        end

        // AND
        alu_and_out   = cpu_A & bus_dout;
        alu_and_flags = cpu_SR;
        alu_and_flags[FLAGS_N] = alu_and_out[7];
        alu_and_flags[FLAGS_Z] = (alu_and_out == 0) ? 1'b1 : 1'b0;

        // EOR
        alu_eor_out   = cpu_A ^ bus_dout;
        alu_eor_flags = cpu_SR;
        alu_eor_flags[FLAGS_N] = alu_eor_out[7];
        alu_eor_flags[FLAGS_Z] = (alu_eor_out == 0) ? 1'b1 : 1'b0;

        // OR
        alu_or_out   = cpu_A | bus_dout;
        alu_or_flags = cpu_SR;
        alu_or_flags[FLAGS_N] = alu_or_out[7];
        alu_or_flags[FLAGS_Z] = (alu_or_out == 0) ? 1'b1 : 1'b0;

        // BIT
        alu_bit_flags          = cpu_SR;
        alu_tmp                = cpu_A & bus_dout;
        alu_bit_flags[FLAGS_Z] = (alu_tmp == 0) ? 1'b1 : 1'b0;
        alu_bit_flags[FLAGS_N] = bus_dout[7];
        alu_bit_flags[FLAGS_V] = bus_dout[6];

        // ASL
        alu_asl_flags = cpu_SR;
        if (opcode_l[3:0] == 4'hA) begin // match 8'h0A ASL and 8'h2A ROL
            alu_asl_flags[FLAGS_C] = cpu_A[7];
            alu_asl_out            = {cpu_A[6:0], opcode_l[5] & cpu_SR[FLAGS_C]};
        end else begin
            alu_asl_flags[FLAGS_C] = bus_dout[7];
            alu_asl_out            = {bus_dout[6:0], opcode_l[5] & cpu_SR[FLAGS_C]};
        end
        alu_asl_flags[FLAGS_N] = alu_asl_out[7];
        alu_asl_flags[FLAGS_Z] = (alu_asl_out == 0) ? 1'b1 : 1'b0;

        // LSR
        alu_lsr_flags = cpu_SR;
        if (opcode_l[3:0] == 4'hA) begin // match 4A LSR and 6A ROR
            alu_lsr_flags[FLAGS_C] = cpu_A[0];
            alu_lsr_out            = {opcode_l[5] & cpu_SR[FLAGS_C], cpu_A[7:1]};
        end else begin
            alu_lsr_flags[FLAGS_C] = bus_dout[0];
            alu_lsr_out            = {opcode_l[5] & cpu_SR[FLAGS_C], bus_dout[7:1]};
        end
        alu_lsr_flags[FLAGS_N] = opcode_l[5] & cpu_SR[FLAGS_C];
        alu_lsr_flags[FLAGS_Z] = (alu_lsr_out == 0) ? 1'b1 : 1'b0;
    end

    reg [15:0] tci_mul_tmp;
    reg [1:0]  mul_cycle;

    // main core
    reg int_is_irq; // 0==nmi, 1==irq
    reg nmi_prev;
    reg nmi_pending;
    always @(posedge clk) begin
        if (~phase & rdy) begin
            // only go to phase==1 when rdy
            phase <= 1'b1;
        end if (phase) begin
            // always go from phase to phase==0
            phase <= 1'b0;
        end
        nmi_prev <= nmi_n;
        if (nmi_prev & ~nmi_n) begin
            nmi_pending <= 1'b1;
        end

        if (~phase) begin
            // commit cpu state
            cpu_A   <= ncpu_A;
            cpu_X   <= ncpu_X;
            cpu_Y   <= ncpu_Y;
            cpu_SP  <= ncpu_SP;
            cpu_PC  <= ncpu_PC;
            cpu_SR  <= ncpu_SR;
        end

        // latch the opcode in cycle 0.0
        if (~phase && bus_cycle == 0) begin
            opcode_l     <= bus_dout;         // latch the opcode
            branch_taken <= 1'b0;             // reset branch taken flag
        end

        if (phase) begin                      // only advance the FSM in cycles x.1
            reset_fsm();

            if (irq_cycle > 0 || (bus_cycle == 0 && (nmi_pending | (~irq_n & ~cpu_SR[FLAGS_I])))) begin
                int_handler();
            end else begin
                // main core execution
                one_hot_vectors();
                remaining_opcodes();
            end          
        end 

        if (~rst_n) begin
            reset_fsm();

            // we're in reset so we effective start a JMP opcode at $FFFB reading the 
            // abs16 from $FFFC.$FFFD
            opcode_l         <= 8'h4C;             // JMP abs16
            cpu_A            <= 8'h00;             // A = 0
            cpu_X            <= 8'h00;             // X = 0
            cpu_Y            <= 8'h00;             // Y = 0
            cpu_SP           <= 8'hFF;             // SP == FF
            cpu_PC           <= RESET_VECTOR;          // we already "read" the JMP opcode
            cpu_SR           <= 8'h00;             // clear flags
            ncpu_A           <= 8'h00;             // A = 0
            ncpu_X           <= 8'h00;             // X = 0
            ncpu_Y           <= 8'h00;             // Y = 0
            ncpu_SP          <= 8'hFF;             // SP == FF
            ncpu_PC          <= RESET_VECTOR;          // we already "read" the JMP opcode
            ncpu_SR          <= 8'h00;             // clear flags

            bus_addr         <= RESET_VECTOR;          // start bus read of first byte
            bus_oe           <= 1'b1;
            bus_cycle        <= 1;
            bus_din          <= 8'h00;
            phase            <= 1'b1;
            int_is_irq       <= 1'b0;
            nmi_pending      <= 1'b0;
            nmi_prev         <= 1'b1;
            bbr_tmp          <= 8'h00;
            cmp_tmp          <= 8'h00;
            incdec_tmp       <= 8'h00;
            addr_done        <= 1'b0;
            addr_type        <= 0;
            rhs_done         <= 1'b0;
            branch_taken     <= 0;
        end
    end

`include "cpu65c02/65c02_x2_retire.v"
`include "cpu65c02/65c02_x2_rhs.v"
`include "cpu65c02/65c02_x2_one_hot.v"
`include "cpu65c02/65c02_x2_int.v"
`include "cpu65c02/65c02_x2_opcodes.v"

    // fetch the next opcode (advances PC as well)
    task fetch_next;
    begin
        bus_addr  <= cpu_PC + 1'b1;
        bus_oe    <= 1'b1;
        bus_cycle <= 0;
        addr_done <= 1'b0;
        rhs_done  <= 1'b0;
        ncpu_PC   <= cpu_PC + 1'b1;
    end
    endtask

    task reset_fsm;
    begin
        bus_cycle        <= bus_cycle + 1'b1;
        bus_wr_en        <= 1'b0;
        bus_oe           <= 1'b0;
        irq_cycle        <= 0;
        mul_cycle        <= 0;
        asl_rmw_cycle    <= 0;
        incdec_rmw_cycle <= 0;
        ijmp_rmw_cycle   <= 0;
        jsr_rmw_cycle    <= 0;
        lsr_rmw_cycle    <= 0;
        rol_rmw_cycle    <= 0;
        ror_rmw_cycle    <= 0;
        store_rmw_cycle  <= 0;
        trbtsb_rmw_cycle <= 0;
    end
    endtask
endmodule