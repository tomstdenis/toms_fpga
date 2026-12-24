// timmy65 SOC
`default_nettype none
`timescale 1ns/1ps

module timmy65_soc #(
    parameter CPU_FREQ_KHZ = 10_000,
    parameter UART_BAUD    = 115_200
) (
    input wire vga_clk,
    input wire cpu_clk,
    input wire rst_n,
    input wire vrst_n,

    // UART
    input wire uart_rx,
    output wire uart_tx,

    // GPIO
    input wire [31:0] gpio_in,
    output reg [31:0] gpio_out,
    output reg [31:0] gpio_oe,

    // VGA
    output reg [3:0] o_vga_r,                     // VGA red channel
    output reg [3:0] o_vga_g,                     // VGA green channel
    output reg [3:0] o_vga_b,                     // VGA blue channel
    output reg       o_vga_v_pulse,               // VGA vertical blank pulse
    output reg       o_vga_h_pulse,               // VGA horizontal blank pulse
    output reg       o_vga_h_blank,               // in hblank region
    output reg       o_vga_v_blank,               // in vblank region
    output reg       o_vga_active                 // in visible range, useful for DVI's "data enable" strobe
);
    // memory regions
    localparam
        MEM_REGION_MAIN_MEM_START = 16'h0000,
        MEM_REGION_MAIN_MEM_END   = 16'h7FFF,
        MEM_REGION_VGA_MEM_START  = 16'hE000,
        MEM_REGION_VGA_MEM_END    = 16'hEFFF,
        MEM_REGION_MMIO_START     = 16'hF000,
        MEM_REGION_MMIO_END       = 16'hF7FF,
        MEM_REGION_ROM_START      = 16'hF800,
        MEM_REGION_ROM_END        = 16'hFFFF;

    // 65C02 CPU
    reg         cpu_nmi_n;
    reg         cpu_irq_n;
    wire [15:0] cpu_bus_addr;
    wire [7:0]  cpu_bus_din;
    reg  [7:0]  cpu_bus_dout;
    wire        cpu_bus_wr_en;
    wire        cpu_bus_oe;
    wire        cpu_phase;

    cpu_65c02 mrpeddle(
        .clk(cpu_clk),
        .rst_n(rst_n),
        .phase(cpu_phase),
        .nmi_n(cpu_nmi_n),
        .irq_n(cpu_irq_n),
        .bus_addr(cpu_bus_addr), .bus_din(cpu_bus_din),
        .bus_dout(cpu_bus_dout), .bus_wr_en(cpu_bus_wr_en),
        .bus_oe(cpu_bus_oe)
    );

    // BUS SELs
    reg bus_main_ram_sel;
    reg bus_vga_ram_sel;
    reg bus_mmio_sel;
    reg bus_rom_sel;
    always @(*) begin
        bus_main_ram_sel     = 0;
        bus_vga_ram_sel      = 0;
        bus_mmio_sel         = 0;
        bus_rom_sel          = 0;
        if (cpu_bus_addr >= MEM_REGION_MAIN_MEM_START && cpu_bus_addr <= MEM_REGION_MAIN_MEM_END) begin
            bus_main_ram_sel = 1;
        end else if (cpu_bus_addr >= MEM_REGION_VGA_MEM_START && cpu_bus_addr <= MEM_REGION_VGA_MEM_END) begin
            bus_vga_ram_sel  = 1;
        end else if (cpu_bus_addr >= MEM_REGION_MMIO_START && cpu_bus_addr <= MEM_REGION_MMIO_END) begin
            bus_mmio_sel     = 1;
        end else if (cpu_bus_addr >= MEM_REGION_ROM_START && cpu_bus_addr <= MEM_REGION_ROM_END) begin
            bus_rom_sel      = 1;
        end
    end

    // MAIN RAM
    reg main_ram_wr_en;
    reg [7:0] main_ram_out;
    reg [7:0] main_ram[0:32767];
    always @(posedge cpu_clk) begin
        if (main_ram_wr_en) begin
            main_ram[cpu_bus_addr[14:0]] <= cpu_bus_din;
        end
    end
    always @(*) begin
        main_ram_wr_en = (bus_main_ram_sel) ? cpu_bus_wr_en : 1'b0;
        main_ram_out   = main_ram[cpu_bus_addr[14:0]];
    end

    // ROM
    reg [7:0] rom_out;
    reg [7:0] rom_mem[0:2047];
    always @(*) begin
        rom_out = rom_mem[cpu_bus_addr[10:0]];
    end
    initial begin
        `include "bios_rom.vh"
    end     

    // MMIO
    reg [7:0] mmio_out;

    // UART
    localparam
`ifndef CPU65C02_DUALCLOCK
        BAUD_DIV   = (CPU_FREQ_KHZ * 1000) / UART_BAUD,
`else
        BAUD_DIV   = (CPU_FREQ_KHZ * 2000) / UART_BAUD,
`endif
        BAUD_WIDTH = $clog2(BAUD_DIV);

    wire [BAUD_WIDTH-1:0] uart_baud = BAUD_DIV;
    reg        uart_tx_start;
    reg [7:0]  uart_tx_data_in;
    wire       uart_tx_fifo_full;
    wire       uart_tx_fifo_empty;
    reg        uart_rx_read;
    wire       uart_rx_ready;
    wire [7:0] uart_rx_byte;
    reg  [2:0] latched_uart;

    uart #(
        .FIFO_DEPTH(16), .RX_ENABLE(1), .TX_ENABLE(1), .BAUD_WIDTH(BAUD_WIDTH)
    ) uart (
        .clk(cpu_clk), .rst_n(rst_n), .baud_div(uart_baud),
        .uart_tx_start(uart_tx_start), .uart_tx_data_in(uart_tx_data_in),
        .uart_tx_pin(uart_tx), .uart_tx_fifo_full(uart_tx_fifo_full),
        .uart_tx_fifo_empty(uart_tx_fifo_empty), .uart_rx_pin(uart_rx),
        .uart_rx_read(uart_rx_read), .uart_rx_ready(uart_rx_ready),
        .uart_rx_byte(uart_rx_byte)
    );

    // VGA 
    reg vga_ram_wr_en;
    reg [7:0] vga_ram_out;
    reg [7:0] vga_ram[0:4095];
    always @(posedge cpu_clk) begin
        if (vga_ram_wr_en) begin
            vga_ram[cpu_bus_addr[11:0]] <= cpu_bus_din;
        end
    end
    always @(*) begin
        vga_ram_wr_en = (bus_vga_ram_sel) ? cpu_bus_wr_en : 1'b0;
        vga_ram_out   = vga_ram[cpu_bus_addr[11:0]];
    end

    wire [11:0] text_vga_rd_addr;
    reg [7:0]   text_vga_rd_data;
    wire        text_vga_h_sync;
    wire        text_vga_h_blank;
    wire        text_vga_v_sync;
    wire        text_vga_v_blank;
    wire        text_vga_active_video;
    wire [3:0]  text_vga_r;
    wire [3:0]  text_vga_g;
    wire [3:0]  text_vga_b;

    always @(posedge vga_clk) begin
        text_vga_rd_data  <= vga_ram[text_vga_rd_addr];
    end

    textmode text(
        .clk(vga_clk), .rst_n(vrst_n),
        .x_dbl(1'b0), .y_dbl(1'b0),
        .rd_data(text_vga_rd_data), .rd_addr(text_vga_rd_addr),
        .h_sync(text_vga_h_sync), .h_blank(text_vga_h_blank),
        .v_sync(text_vga_v_sync), .v_blank(text_vga_v_blank),
        .vga_r(text_vga_r), .vga_g(text_vga_g), .vga_b(text_vga_b)
    );

    // Timer
    reg [15:0] timer_counter;
    reg [15:0] timer_reload;

    // Interrupt controller
    localparam
        INT_UART_RX_READY = 0,
        INT_TIMER         = 1,
        INT_VGA_VSYNC     = 2,
        INT_VGA_HSYNC     = 3;

    reg [7:0] int_enable;
    reg [7:0] int_pending;
    reg [2:0] vga_vsync_l;
    reg [2:0] vga_hsync_l;

    // MMIO offsets from $F000
    localparam
        MMIO_UART_DATA       = 11'h000,
        MMIO_UART_STATUS     = 11'h001,
        MMIO_GPIO_DATA0      = 11'h002,
        MMIO_GPIO_DATA1      = 11'h003,
        MMIO_GPIO_DATA2      = 11'h004,
        MMIO_GPIO_DATA3      = 11'h005,
        MMIO_GPIO_DATA0_W1C  = 11'h006,
        MMIO_GPIO_DATA1_W1C  = 11'h007,
        MMIO_GPIO_DATA2_W1C  = 11'h008,
        MMIO_GPIO_DATA3_W1C  = 11'h009,
        MMIO_GPIO_DATA0_W1S  = 11'h00A,
        MMIO_GPIO_DATA1_W1S  = 11'h00B,
        MMIO_GPIO_DATA2_W1S  = 11'h00C,
        MMIO_GPIO_DATA3_W1S  = 11'h00D,
        MMIO_GPIO_DATA0_W1T  = 11'h00E,
        MMIO_GPIO_DATA1_W1T  = 11'h00F,
        MMIO_GPIO_DATA2_W1T  = 11'h010,
        MMIO_GPIO_DATA3_W1T  = 11'h011,
        MMIO_GPIO_DIR0       = 11'h012,
        MMIO_GPIO_DIR1       = 11'h013,
        MMIO_GPIO_DIR2       = 11'h014,
        MMIO_GPIO_DIR3       = 11'h015,
        MMIO_GPIO_DIR0_W1C   = 11'h016,
        MMIO_GPIO_DIR1_W1C   = 11'h017,
        MMIO_GPIO_DIR2_W1C   = 11'h018,
        MMIO_GPIO_DIR3_W1C   = 11'h019,
        MMIO_GPIO_DIR0_W1S   = 11'h01A,
        MMIO_GPIO_DIR1_W1S   = 11'h01B,
        MMIO_GPIO_DIR2_W1S   = 11'h01C,
        MMIO_GPIO_DIR3_W1S   = 11'h01D,
        MMIO_GPIO_DIR0_W1T   = 11'h01E,
        MMIO_GPIO_DIR1_W1T   = 11'h01F,
        MMIO_GPIO_DIR2_W1T   = 11'h020,
        MMIO_GPIO_DIR3_W1T   = 11'h021,
        MMIO_INT_ENABLE      = 11'h022,
        MMIO_INT_PENDING     = 11'h023,
        MMIO_TIMER_LO        = 11'h024,
        MMIO_TIMER_HI        = 11'h025;

    reg [10:0] mmio_addr;
    always @(*) begin
        mmio_addr = cpu_bus_addr[10:0];
    end

    // latch VGA signals (TODO: mux with tilemode engine later)
    always @(posedge vga_clk) begin
        o_vga_active  <= text_vga_active_video;
        o_vga_h_pulse <= text_vga_h_sync;
        o_vga_h_blank <= text_vga_h_blank;
        o_vga_v_pulse <= text_vga_v_sync;
        o_vga_v_blank <= text_vga_v_blank;
        o_vga_r       <= text_vga_r;
        o_vga_g       <= text_vga_g;
        o_vga_b       <= text_vga_b;
    end

    // BUS
    always @(*) begin
        cpu_bus_dout = 8'hFF;
        if (cpu_bus_oe) begin
            case (1'b1)
                bus_main_ram_sel: cpu_bus_dout = main_ram_out;
                bus_vga_ram_sel:  cpu_bus_dout = vga_ram_out;
                bus_mmio_sel:     cpu_bus_dout = mmio_out;
                bus_rom_sel:      cpu_bus_dout = rom_out;
            endcase
        end
    end

    // Combinational MMIO read mux (avoids 1-cycle zeroing)
    always @(*) begin
        case (cpu_bus_addr[10:0])
            MMIO_UART_DATA:   mmio_out = uart_rx_byte;
            MMIO_UART_STATUS: mmio_out = {uart_tx_fifo_empty, uart_tx_fifo_full, 5'b0, latched_uart[2]};
            MMIO_GPIO_DATA0, MMIO_GPIO_DATA0_W1T, MMIO_GPIO_DATA0_W1S, MMIO_GPIO_DATA0_W1T: mmio_out = gpio_in[7:0];
            MMIO_GPIO_DATA1, MMIO_GPIO_DATA1_W1T, MMIO_GPIO_DATA1_W1S, MMIO_GPIO_DATA1_W1T: mmio_out = gpio_in[15:8];
            MMIO_GPIO_DATA2, MMIO_GPIO_DATA2_W1T, MMIO_GPIO_DATA2_W1S, MMIO_GPIO_DATA2_W1T: mmio_out = gpio_in[23:16];
            MMIO_GPIO_DATA3, MMIO_GPIO_DATA3_W1T, MMIO_GPIO_DATA3_W1S, MMIO_GPIO_DATA3_W1T: mmio_out = gpio_in[31:24];
            MMIO_GPIO_DIR0,  MMIO_GPIO_DIR0_W1T,  MMIO_GPIO_DIR0_W1S,  MMIO_GPIO_DIR0_W1T:  mmio_out = gpio_oe[7:0];
            MMIO_GPIO_DIR1,  MMIO_GPIO_DIR1_W1T,  MMIO_GPIO_DIR1_W1S,  MMIO_GPIO_DIR1_W1T:  mmio_out = gpio_oe[15:8];
            MMIO_GPIO_DIR2,  MMIO_GPIO_DIR2_W1T,  MMIO_GPIO_DIR2_W1S,  MMIO_GPIO_DIR2_W1T:  mmio_out = gpio_oe[23:16];
            MMIO_GPIO_DIR3,  MMIO_GPIO_DIR3_W1T,  MMIO_GPIO_DIR3_W1S,  MMIO_GPIO_DIR3_W1T:  mmio_out = gpio_oe[31:24];
            MMIO_INT_ENABLE:  mmio_out = int_enable;
            MMIO_INT_PENDING: mmio_out = int_pending;
            MMIO_TIMER_LO:    mmio_out = timer_reload[7:0];
            MMIO_TIMER_HI:    mmio_out = timer_reload[15:8];
            default:          mmio_out = 8'h00;
        endcase
    end

    // BUS fabric
    always @(posedge cpu_clk) begin
        uart_tx_start <= 1'b0;
        uart_rx_read  <= 1'b0;
        latched_uart  <= {latched_uart[2] | latched_uart[1], latched_uart[0], 1'b0};
        cpu_irq_n     <= ~|(int_enable & int_pending);

        if (latched_uart == 3'b000 && uart_rx_ready) begin
            uart_rx_read  <= 1'b1;
            latched_uart  <= 3'b001;
        end

        // are we approaching a posedge of the latched uart?
        if (~latched_uart[2] & latched_uart[1]) begin
            int_pending[INT_UART_RX_READY] <= 1'b1;
        end

        // handle VGA V/H sync ints
        vga_vsync_l <= {vga_vsync_l[1:0], o_vga_v_blank};
        if (~vga_vsync_l[2] & vga_vsync_l[1]) begin
            int_pending[INT_VGA_VSYNC] <= 1'b1;
        end

        vga_hsync_l <= {vga_hsync_l[1:0], o_vga_h_blank};
        if (~vga_hsync_l[2] & vga_hsync_l[1]) begin
            int_pending[INT_VGA_HSYNC] <= 1'b1;
        end

        if (cpu_phase) begin
            // timer counter
            timer_counter <= timer_counter - 1'b1;
            if (timer_counter == 0) begin
                timer_counter          <= timer_reload;
                int_pending[INT_TIMER] <= 1'b1;
            end

            // handle MMIO
            if (bus_mmio_sel) begin
                if (cpu_bus_wr_en) begin // CPU writes
                    // UART
                    if (mmio_addr == MMIO_UART_DATA) begin
                        // writing to UART
                        if (~uart_tx_fifo_full) begin
                            uart_tx_start   <= 1'b1;
                            uart_tx_data_in <= cpu_bus_din;
                        end

                    // GPIO DATA Write Literal
                    end else if (mmio_addr == MMIO_GPIO_DATA0) begin
                        gpio_out[7:0] <= cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DATA1) begin
                        gpio_out[15:8] <= cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DATA2) begin
                        gpio_out[23:16] <= cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DATA3) begin
                        gpio_out[31:24] <= cpu_bus_din;
                    // GPIO DATA Write (1) to Clear
                    end else if (mmio_addr == MMIO_GPIO_DATA0_W1C) begin
                        gpio_out[7:0] <= gpio_out[7:0] & ~cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DATA1_W1C) begin
                        gpio_out[15:8] <= gpio_out[15:8] & ~cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DATA2_W1C) begin
                        gpio_out[23:16] <= gpio_out[23:16] & ~cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DATA3_W1C) begin
                        gpio_out[31:24] <= gpio_out[31:24] & ~cpu_bus_din;
                    // GPIO DATA Write (1) to Set
                    end else if (mmio_addr == MMIO_GPIO_DATA0_W1S) begin
                        gpio_out[7:0] <= gpio_out[7:0] | cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DATA1_W1S) begin
                        gpio_out[15:8] <= gpio_out[15:8] | cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DATA2_W1S) begin
                        gpio_out[23:16] <= gpio_out[23:16] | cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DATA3_W1S) begin
                        gpio_out[31:24] <= gpio_out[31:24] | cpu_bus_din;
                    // GPIO DATA Write (1) to Toggle
                    end else if (mmio_addr == MMIO_GPIO_DATA0_W1T) begin
                        gpio_out[7:0] <= gpio_out[7:0] ^ cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DATA1_W1T) begin
                        gpio_out[15:8] <= gpio_out[15:8] ^ cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DATA2_W1T) begin
                        gpio_out[23:16] <= gpio_out[23:16] ^ cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DATA3_W1T) begin
                        gpio_out[31:24] <= gpio_out[31:24] ^ cpu_bus_din;

                    // GPIO DIR Write Literal
                    end else if (mmio_addr == MMIO_GPIO_DIR0) begin
                        gpio_oe[7:0] <= cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DIR1) begin
                        gpio_oe[15:8] <= cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DIR2) begin
                        gpio_oe[23:16] <= cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DIR3) begin
                        gpio_oe[31:24] <= cpu_bus_din; 
                    // GPIO DIR Write (1) to Clear
                    end else if (mmio_addr == MMIO_GPIO_DIR0_W1C) begin
                        gpio_oe[7:0] <= gpio_oe[7:0] & ~cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DIR1_W1C) begin
                        gpio_oe[15:8] <= gpio_oe[15:8] & ~cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DIR2_W1C) begin
                        gpio_oe[23:16] <= gpio_oe[23:16] & ~cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DIR3_W1C) begin
                        gpio_oe[31:24] <= gpio_oe[31:24] & ~cpu_bus_din; 
                    // GPIO DIR Write (1) to Set
                    end else if (mmio_addr == MMIO_GPIO_DIR0_W1S) begin
                        gpio_oe[7:0] <= gpio_oe[7:0] | cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DIR1_W1S) begin
                        gpio_oe[15:8] <= gpio_oe[15:8] | cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DIR2_W1S) begin
                        gpio_oe[23:16] <= gpio_oe[23:16] | cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DIR3_W1S) begin
                        gpio_oe[31:24] <= gpio_oe[31:24] | cpu_bus_din; 
                    // GPIO DIR Write (1) to Toggle
                    end else if (mmio_addr == MMIO_GPIO_DIR0_W1S) begin
                        gpio_oe[7:0] <= gpio_oe[7:0] ^ cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DIR1_W1S) begin
                        gpio_oe[15:8] <= gpio_oe[15:8] ^ cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DIR2_W1S) begin
                        gpio_oe[23:16] <= gpio_oe[23:16] ^ cpu_bus_din;
                    end else if (mmio_addr == MMIO_GPIO_DIR3_W1S) begin
                        gpio_oe[31:24] <= gpio_oe[31:24] ^ cpu_bus_din; 

                    // INT Controller
                    end else if (mmio_addr == MMIO_INT_ENABLE) begin
                        int_enable  <= cpu_bus_din;
                    end else if (mmio_addr == MMIO_INT_PENDING) begin
                        // W1C
                        int_pending <= int_pending & ~cpu_bus_din;

                    // TIMER
                    end else if (mmio_addr == MMIO_TIMER_LO) begin
                        timer_reload[7:0]  <= cpu_bus_din;
                    end else if (mmio_addr == MMIO_TIMER_HI) begin
                        timer_reload[15:8]     <= cpu_bus_din;
                        timer_counter          <= {cpu_bus_din, timer_reload[7:0]};
                        int_pending[INT_TIMER] <= 1'b0;
                    end
                end else if (cpu_bus_oe) begin // CPU reads
                    if (mmio_addr == MMIO_UART_DATA) begin
                        if (latched_uart[2]) begin
                            latched_uart <= 3'b000;
                        end
                    end
                end
            end
        end

        if (~rst_n) begin
            cpu_irq_n     <= 1'b1;
            cpu_nmi_n     <= 1'b1;
            gpio_oe       <= 32'h00000000;
            gpio_out      <= 32'hFFFFFFFF;
            latched_uart  <= 3'b000;
            int_enable    <= 8'h00;
            int_pending   <= 8'h00;
            timer_reload  <= 0;
            timer_counter <= 0;
        end
    end

endmodule

`ifndef CPU65C02_DUALCLOCK    
    `include "cpu65c02/65c02.v"
`else
    `include "cpu65c02/65c02_x2.v"
`endif

`include "comms/uart/rx_uart.v"
`include "comms/uart/tx_uart.v"
`include "comms/uart/uart.v"
`include "vga/blocks/textmode.v"