// timmy65 SOC
`default_nettype none
`timescale 1ns/1ps

module timmy65_dma(
    input wire clk,
    input wire rst_n,

    output reg        phase,

    input wire [15:0] src_addr,
    input wire [7:0]  src_stride,
    input wire [15:0] dst_addr,
    input wire [7:0]  dst_stride,
    input wire [15:0] cmd_len,
    input wire [7:0]  dma_ctrl,

    output reg [15:0] bus_addr,
    output reg [7:0]  bus_din,
    output reg        bus_wr_en,
    output reg        bus_oe,
    input wire [7:0]  bus_dout,

    input  wire       go,
    output reg        idle,
    output reg        done
);

    reg [15:0] src_addr_l;
    reg [7:0]  src_stride_l;
    reg [15:0] dst_addr_l;
    reg [7:0]  dst_stride_l;
    reg [15:0] cmd_len_l;
    reg [7:0]  dma_ctrl_l;

    localparam
        DMA_CTRL_SRCINC = 0,
        DMA_CTRL_DSTINC = 1;

    reg [2:0] fsm_state;

    localparam
        FSM_IDLE       = 0,
        FSM_WORK_READ  = 1,
        FSM_WORK_WRITE = 2,
        FSM_RETIRE     = 3,
        FSM_SPIN       = 4;

    always @(posedge clk) begin
        done      <= 1'b0;

        if (go | ~idle) begin
            phase <= ~phase;
        end else begin
            phase <= 1'b0;
        end

        if (phase) begin
            bus_wr_en <= 1'b0;
            bus_oe    <= 1'b0;
            case (fsm_state)
                FSM_IDLE: begin
                    dma_ctrl_l   <= dma_ctrl;
                    src_addr_l   <= src_addr;
                    dst_addr_l   <= dst_addr;
                    src_stride_l <= src_stride;
                    dst_stride_l <= dst_stride;
                    cmd_len_l    <= cmd_len;
                    fsm_state    <= FSM_WORK_READ;
                    idle         <= 1'b0;
                end
                FSM_WORK_READ: begin
                    bus_addr   <= src_addr_l;
                    bus_oe     <= 1'b1;
                    src_addr_l <= dma_ctrl_l[DMA_CTRL_SRCINC] ? (src_addr_l + src_stride_l) : src_addr_l;
                    fsm_state  <= FSM_WORK_WRITE;
                    cmd_len_l  <= cmd_len_l - 1'b1;
                end
                FSM_WORK_WRITE: begin
                    bus_addr   <= dst_addr_l;
                    bus_wr_en  <= 1'b1;
                    bus_din    <= bus_dout;
                    dst_addr_l <= dma_ctrl_l[DMA_CTRL_DSTINC] ? (dst_addr_l + dst_stride_l) : dst_addr_l;
                    if (cmd_len_l != 0) begin
                        fsm_state <= FSM_WORK_READ;
                    end else begin
                        fsm_state <= FSM_SPIN;
                    end
                end
                FSM_SPIN: begin                     // burn a cycle
                    done      <= 1'b1;
                    fsm_state <= FSM_RETIRE;
                end
                FSM_RETIRE: begin
                    if (~go) begin
                        fsm_state <= FSM_IDLE;
                        idle      <= 1'b1;
                    end
                end
            endcase
        end

        if (~rst_n) begin
            phase        <= 1'b0;
            src_addr_l   <= 0;
            dst_addr_l   <= 0;
            cmd_len_l    <= 0;
            dma_ctrl_l   <= 0;
            src_stride_l <= 0;
            dst_stride_l <= 0;
            fsm_state    <= FSM_IDLE;
            idle         <= 1'b1;
            done         <= 1'b0;
            bus_addr     <= 0;
            bus_din      <= 0;
            bus_wr_en    <= 1'b0;
            bus_oe       <= 1'b0;
        end
    end
endmodule

module timmy65_soc #(
    parameter CPU_FREQ_KHZ     = 10_000,            // 65C02 effective clock rate
    parameter UART_BAUD        = 115_200,
    parameter TEXTMODE_CLK_REG = 1'b1,              // textmode clocking mode
    parameter CPU65C02_TCI     = 1'b0,              // Tom's Custom Instructions
    parameter DUALCORE         = 1'b0,              // 2x 65C02
    parameter DUALCORE_MMIO    = 1'b0               // Allow core2 to access MMIO
) (
    input wire vga_clk,
    input wire cpu_clk,
    input wire ram_clk,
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
        MEM_REGION_MAIN_MEM_START  = 16'h0000,   // 32KB main ram
        MEM_REGION_MAIN_MEM_END    = 16'h7FFF,
        MEM_REGION_MAIN2_MEM_START = 16'h8000,  // 16KB extra ram
        MEM_REGION_MAIN2_MEM_END   = 16'hBFFF,
        MEM_REGION_SPRIV_START     = 16'hD800,
        MEM_REGION_SPRIV_END       = 16'hDFFF,
        MEM_REGION_VGA_MEM_START   = 16'hE000,
        MEM_REGION_VGA_MEM_END     = 16'hEFFF,
        MEM_REGION_MMIO_START      = 16'hF000,
        MEM_REGION_MMIO_END        = 16'hF7FF,
        MEM_REGION_ROM_START       = 16'hF800,
        MEM_REGION_ROM_END         = 16'hFFFF;

    // 65C02 CPU
    reg         cpu_nmi_n;
    reg         cpu_irq_n;
    wire [15:0] cpu_bus_addr;
    wire [7:0]  cpu_bus_din;
    reg  [7:0]  cpu_bus_dout;
    wire        cpu_bus_wr_en;
    wire        cpu_bus_oe;
    wire        cpu_phase;

    reg  [15:0] cpu_bus_addr_l;
    reg  [7:0]  cpu_bus_din_l;
    reg         cpu_bus_wr_en_l;
    reg         cpu_bus_oe_l;

    always @(posedge cpu_clk) begin
        if (~cpu_phase) begin
            cpu_bus_addr_l  <= cpu_bus_addr;
            cpu_bus_din_l   <= cpu_bus_din;
            cpu_bus_wr_en_l <= cpu_bus_wr_en;
            cpu_bus_oe_l    <= cpu_bus_oe;
        end
    end

    cpu_65c02 #(
        .CPU65C02_TCI(CPU65C02_TCI)
    ) mrpeddle (
        .rdy(1'b1),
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
// BUS SELs
    reg bus_main_ram_sel;
    reg bus_main2_ram_sel;
    reg bus_priv_ram_sel;
    reg bus_vga_ram_sel;
    reg bus_mmio_sel;
    reg bus_rom_sel;

    always @(*) begin
        // optimized selectors...
        bus_main_ram_sel  = ~cpu_bus_addr[15];                      // 0000..7FFF
        bus_main2_ram_sel = cpu_bus_addr[15:14] == 2'b10;           // 8000..BFFF
        bus_priv_ram_sel  = cpu_bus_addr[15:11] == 5'b11011;        // D800..DFFF
        bus_vga_ram_sel   = cpu_bus_addr[15:12] == 4'hE;            // E000..EFFF
        bus_mmio_sel      = cpu_bus_addr[15:11] == 5'b11110;        // F000..F7FF
        bus_rom_sel       = cpu_bus_addr[15:11] == 5'b11111;        // F800..FFFF
    end

    // 2nd port's data out
    reg  [7:0]  sbus_dout;

    // 2nd CPU cuz I'm mad with power
    reg         scpu_nmi_n;
    reg         scpu_irq_n;
    reg         scpu_rst_n;
    wire [15:0] scpu_bus_addr;
    wire [7:0]  scpu_bus_din;
    reg         scpu_bus_wr_en;
    reg         scpu_bus_oe;
    wire        tscpu_bus_wr_en;
    wire        tscpu_bus_oe;
    wire        scpu_phase;
    reg [2:0]   scpu_ctrl;
    reg         scpu_rdy;

    always @(*) begin
        if (DUALCORE == 1'b1) begin
            scpu_rst_n     = scpu_ctrl[0];
            scpu_irq_n     = scpu_ctrl[1];
            scpu_nmi_n     = scpu_ctrl[2];
            scpu_bus_oe    = tscpu_bus_oe;
            scpu_bus_wr_en = tscpu_bus_wr_en;
        end else begin
            scpu_rst_n     = 1'b0;
            scpu_irq_n     = 1'b1;
            scpu_nmi_n     = 1'b1;
            scpu_bus_oe    = 1'b0;
            scpu_bus_wr_en = 1'b0;
        end
    end

    reg  [15:0] scpu_bus_addr_l;
    reg  [7:0]  scpu_bus_din_l;
    reg         scpu_bus_wr_en_l;
    reg         scpu_bus_oe_l;

    always @(posedge cpu_clk) begin
        if (~scpu_phase) begin
            scpu_bus_addr_l  <= scpu_bus_addr;
            scpu_bus_din_l   <= scpu_bus_din;
            scpu_bus_wr_en_l <= scpu_bus_wr_en;
            scpu_bus_oe_l    <= scpu_bus_oe;
        end
    end

    cpu_65c02 #(
        .CPU65C02_TCI(CPU65C02_TCI),
        .IRQ_VECTOR(16'hBFFA),   // IRQ at BFFA.BFFB
        .RESET_VECTOR(16'hBFF8), // RESET at BFF8.BFF9
        .NMI_VECTOR(16'hBFF6)    // NMI at BFF6.BFF7
    ) mrpeddle_brother(
        .rdy(scpu_rdy),
        .clk(cpu_clk),
        .rst_n(scpu_rst_n),
        .phase(scpu_phase),
        .nmi_n(scpu_nmi_n),
        .irq_n(scpu_irq_n),
        .bus_addr(scpu_bus_addr), .bus_din(scpu_bus_din),
        .bus_dout(sbus_dout), .bus_wr_en(tscpu_bus_wr_en),
        .bus_oe(tscpu_bus_oe)
    );

    // timmy65 dma also uses 2nd bus port
    wire       dma_phase;
    reg [15:0] dma_src_addr;
    reg [7:0]  dma_src_stride;
    reg [15:0] dma_dst_addr;
    reg [7:0]  dma_dst_stride;
    reg [15:0] dma_cmd_len;
    reg [7:0]  dma_ctrl;
    reg        dma_go;
    wire       dma_idle;
    wire       dma_done;

    wire [15:0] dma_bus_addr;
    wire [7:0]  dma_bus_din;
    wire        dma_bus_wr_en;
    wire        dma_bus_oe;
    reg  [15:0] dma_bus_addr_l;
    reg  [7:0]  dma_bus_din_l;
    reg         dma_bus_wr_en_l;
    reg         dma_bus_oe_l;
    reg [7:0]   dma_ctrl_reg;

    always @(posedge cpu_clk) begin
        dma_bus_addr_l  <= dma_bus_addr;
        dma_bus_din_l   <= dma_bus_din;
        dma_bus_wr_en_l <= dma_bus_wr_en;
        dma_bus_oe_l    <= dma_bus_oe;
    end

    timmy65_dma MrMove(
        .clk(cpu_clk), .rst_n(rst_n), .phase(dma_phase),
        .src_addr(dma_src_addr), .dst_addr(dma_dst_addr), .cmd_len(dma_cmd_len), .dma_ctrl(dma_ctrl),
        .src_stride(dma_src_stride), .dst_stride(dma_dst_stride),
        .bus_addr(dma_bus_addr), .bus_din(dma_bus_din), .bus_wr_en(dma_bus_wr_en), .bus_oe(dma_bus_oe),
        .bus_dout(sbus_dout),
        .idle(dma_idle), .done(dma_done), .go(dma_go)
    );

    // 2nd bus port muxing
    reg        sbus_sel;
    reg [15:0] sbus_addr;
    reg        sbus_wr_en;
    reg        sbus_oe;
    reg [7:0]  sbus_din;
    reg [15:0] sbus_addr_l;
    reg [7:0]  sbus_din_l;
    reg        sbus_wr_en_l;
    reg        sbus_oe_l;
    reg        sbus_phase;

    always @(*) begin
        sbus_addr    = 0;
        sbus_wr_en   = 0;
        sbus_oe      = 0;
        sbus_din     = 0;
        sbus_addr_l  = 0;
        sbus_din_l   = 0;
        sbus_wr_en_l = 0;
        sbus_oe_l    = 0;
        sbus_phase   = 0;
        case (sbus_sel)
            0: begin
                sbus_addr    = scpu_bus_addr;
                sbus_wr_en   = scpu_bus_wr_en;
                sbus_oe      = scpu_bus_oe;
                sbus_din     = scpu_bus_din;
                sbus_addr_l  = scpu_bus_addr_l;
                sbus_din_l   = scpu_bus_din_l;
                sbus_wr_en_l = scpu_bus_wr_en_l;
                sbus_oe_l    = scpu_bus_oe_l;
                sbus_phase   = scpu_phase;
            end
            1: begin
                sbus_addr    = dma_bus_addr;
                sbus_wr_en   = dma_bus_wr_en;
                sbus_oe      = dma_bus_oe;
                sbus_din     = dma_bus_din;
                sbus_addr_l  = dma_bus_addr_l;
                sbus_din_l   = dma_bus_din_l;
                sbus_wr_en_l = dma_bus_wr_en_l;
                sbus_oe_l    = dma_bus_oe_l;
                sbus_phase   = dma_phase;
            end
        endcase
    end

    // 2nd port BUS SELs
    reg sbus_main_ram_sel;
    reg sbus_main2_ram_sel;
    reg sbus_priv_ram_sel;
    reg sbus_mmio_sel;

    always @(*) begin
        sbus_main_ram_sel  = ~sbus_addr[15] & |sbus_addr[14:11];     // 0800..7FFF
        sbus_main2_ram_sel = sbus_addr[15:14] == 2'b10;              // 8000..BFFF
        sbus_priv_ram_sel  = ~|sbus_addr[15:11];                     // 0000..07FF (comment fixed)
        sbus_mmio_sel      = sbus_addr[15:11] == 5'b11110;           // F000..F7FF
    end

    // MAIN RAM (32 KB True Dual-Port BSRAM)
    wire       main_ram_wr_en  = bus_main_ram_sel  ? cpu_bus_wr_en : 1'b0;
    wire       smain_ram_wr_en = sbus_main_ram_sel ? sbus_wr_en : 1'b0;
    reg [7:0]  main_ram[0:32767];
    reg [14:0] main_ram_addr;
    reg [14:0] smain_ram_addr;
    wire [7:0] main_ram_out    = main_ram[main_ram_addr];
    wire [7:0] smain_ram_out   = main_ram[smain_ram_addr];
    always @(posedge ram_clk) begin
        if (main_ram_wr_en) begin
            main_ram[cpu_bus_addr[14:0]] <= cpu_bus_din;
        end
        main_ram_addr <= cpu_bus_addr[14:0];
        if (smain_ram_wr_en) begin
            main_ram[sbus_addr[14:0]] <= sbus_din;
        end
        smain_ram_addr <= sbus_addr[14:0];
    end

    // MAIN2 RAM (16KB TDP BRAM)
    wire       main2_ram_wr_en  = bus_main2_ram_sel  ? cpu_bus_wr_en  : 1'b0;
    wire       smain2_ram_wr_en = sbus_main2_ram_sel ? sbus_wr_en : 1'b0;
    reg [7:0]  main2_ram[0:16383];
    reg [13:0] main2_ram_addr;
    reg [13:0] smain2_ram_addr;
    wire [7:0] main2_ram_out    = main2_ram[main2_ram_addr];
    wire [7:0] smain2_ram_out   = main2_ram[smain2_ram_addr];
    always @(posedge ram_clk) begin
        if (main2_ram_wr_en) begin
            main2_ram[cpu_bus_addr[13:0]] <= cpu_bus_din;
        end
        main2_ram_addr <= cpu_bus_addr[13:0];
        if (smain2_ram_wr_en) begin
            main2_ram[sbus_addr[13:0]] <= sbus_din;
        end
        smain2_ram_addr <= sbus_addr[13:0];
    end

    // 2nd port private RAM (2 KB)
    wire       priv_ram_wr_en  = bus_priv_ram_sel ? cpu_bus_wr_en : 1'b0;
    wire       spriv_ram_wr_en = sbus_priv_ram_sel ? sbus_wr_en : 1'b0;
    reg [7:0]  priv_ram[0:2047];
    reg [10:0] priv_ram_addr;
    reg [10:0] spriv_ram_addr;
    wire [7:0] spriv_ram_out   = priv_ram[spriv_ram_addr];
    wire [7:0] priv_ram_out    = priv_ram[priv_ram_addr];
    always @(posedge ram_clk) begin
        if (priv_ram_wr_en) begin
            priv_ram[cpu_bus_addr[10:0]] <= cpu_bus_din;
        end
        priv_ram_addr <= cpu_bus_addr[10:0];
        if (spriv_ram_wr_en) begin
            priv_ram[sbus_addr[10:0]] <= sbus_din;
        end
        spriv_ram_addr <= sbus_addr[10:0];
    end

    // ROM
    reg [7:0] rom_out;
    reg [7:0] rom_mem[0:2047];
    reg [10:0] rom_addr;
    always @(posedge ram_clk) begin
        rom_addr <= cpu_bus_addr[10:0];
    end
    always @(*) begin
        rom_out = rom_mem[rom_addr];
    end
    initial begin
`ifdef WOZBIOS
        `include "wozbios_rom.vh"
`else
        `include "bios_rom.vh"
`endif
    end     

    // MMIO
    reg [7:0] mmio_out;
    reg [7:0] smmio_out;

    // UART
    localparam
        BAUD_DIV   = (CPU_FREQ_KHZ * 2000) / UART_BAUD,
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
    reg [7:0] video_ctrl;
    reg       vga_ram_wr_en;
    reg [7:0] vga_ram_out;
    reg [7:0] vga_ram[0:4095];
    reg [11:0] vga_addr;
    always @(posedge ram_clk) begin
        if (vga_ram_wr_en) begin
            vga_ram[cpu_bus_addr[11:0]] <= cpu_bus_din;
        end
        vga_addr <= cpu_bus_addr[11:0];
    end
    always @(*) begin
        vga_ram_wr_en = (bus_vga_ram_sel) ? cpu_bus_wr_en : 1'b0;
        vga_ram_out   = vga_ram[vga_addr];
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

    textmode #(.CLK_REG(TEXTMODE_CLK_REG)) text(
        .clk(vga_clk), .rst_n(vrst_n),
        .x_dbl(1'b0), .y_dbl(1'b0),
        .rd_data(text_vga_rd_data), .rd_addr(text_vga_rd_addr),
        .h_sync(text_vga_h_sync), .h_blank(text_vga_h_blank),
        .v_sync(text_vga_v_sync), .v_blank(text_vga_v_blank), .active_video(text_vga_active_video),
        .vga_r(text_vga_r), .vga_g(text_vga_g), .vga_b(text_vga_b)
    );

    // Tilemode 
    wire        tile_vga_h_sync;
    wire        tile_vga_h_blank;
    wire        tile_vga_v_sync;
    wire        tile_vga_v_blank;
    wire        tile_vga_active_video;
    wire [3:0]  tile_vga_r;
    wire [3:0]  tile_vga_g;
    wire [3:0]  tile_vga_b;
    reg  [15:0] tile_addr;
    reg         tile_wr_en;
    reg  [7:0]  tile_data_in;
    reg  [7:0]  tile_stride;
    wire [7:0]  tile_data_out;

    tilemode MrTiles(
        .cpu_clk(cpu_clk), .vga_clk(vga_clk), .rst_n(vrst_n),
        .cpu_wr_en(tile_wr_en), .cpu_addr(tile_addr), .cpu_data_in(tile_data_in), .cpu_data_out(tile_data_out),
        .h_sync(tile_vga_h_sync), .h_blank(tile_vga_h_blank),
        .v_sync(tile_vga_v_sync), .v_blank(tile_vga_v_blank), .active_video(tile_vga_active_video),
        .vga_r(tile_vga_r), .vga_g(tile_vga_g), .vga_b(tile_vga_b)
    );

    // Timer
    reg [15:0] timer_counter;
    reg [15:0] timer_reload;

    // Interrupt controller
    localparam
        INT_UART_RX_READY  = 0,
        INT_TIMER          = 1,
        INT_VGA_VSYNC      = 2,
        INT_VGA_HSYNC      = 3,
        INT_CORE2_DOORBELL = 4,
        INT_DMA            = 5;

    reg [7:0] int_enable;
    reg [7:0] int_pending;
    reg [2:0] vga_vsync_l;
    reg [2:0] vga_hsync_l;

    // MMIO offsets from $F000 for Core1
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
        MMIO_TIMER_HI        = 11'h025,
        MMIO_VIDEO_CTRL      = 11'h026,
        MMIO_TILE_ADDR_LO    = 11'h027,     // 16-bit pointer into tilemode's VRAM (not addressable by 65C02 directly)
        MMIO_TILE_ADDR_HI    = 11'h028,
        MMIO_TILE_ADDR_STRIDE= 11'h029,     // address will auto increment by this amount on each read/write
        MMIO_TILE_DATA       = 11'h02A,
        MMIO_SCPU_CTRL       = 11'h02B,
        CORE2_MMIO_DOORBELL  = 11'h02C,     // Write anything to trigger INT_CORE2_DOORBELL
        MMIO_DMA_SRCHI       = 11'h02D,
        MMIO_DMA_SRCLO       = 11'h02E,
        MMIO_DMA_DSTHI       = 11'h02F,
        MMIO_DMA_DSTLO       = 11'h030,
        MMIO_DMA_LENHI       = 11'h031,
        MMIO_DMA_LENLO       = 11'h032,
        MMIO_DMA_SRC_STRIDE  = 11'h033,
        MMIO_DMA_DST_STRIDE  = 11'h034,
        MMIO_DMA_CTRL        = 11'h035;

    reg [10:0] mmio_addr;
    reg [10:0] smmio_addr;
    always @(*) begin
        mmio_addr  = cpu_bus_addr_l[10:0];
        smmio_addr = sbus_addr_l[10:0];
    end

    // latch VGA signals
    reg [2:0] vga_video_ctrl0;
    reg [2:0] vga_video_ctrl1;
    always @(posedge vga_clk) begin
        vga_video_ctrl0 <= {vga_video_ctrl0[1:0], video_ctrl[0]};     // 2FF in the CPU video_ctrl lower bit
        vga_video_ctrl1 <= {vga_video_ctrl1[1:0], video_ctrl[1]};     // 2FF in the CPU video_ctrl next bit
        if (vga_video_ctrl1[2]) begin
            // display turned off
            o_vga_active  <= 0;
            o_vga_h_pulse <= 0;
            o_vga_h_blank <= 0;
            o_vga_v_pulse <= 0;
            o_vga_v_blank <= 0;
            o_vga_r       <= 0;
            o_vga_g       <= 0;
            o_vga_b       <= 0;
        end else begin
            if (vga_video_ctrl0[2]) begin
                o_vga_active  <= tile_vga_active_video;
                o_vga_h_pulse <= tile_vga_h_sync;
                o_vga_h_blank <= tile_vga_h_blank;
                o_vga_v_pulse <= tile_vga_v_sync;
                o_vga_v_blank <= tile_vga_v_blank;
                o_vga_r       <= tile_vga_r;
                o_vga_g       <= tile_vga_g;
                o_vga_b       <= tile_vga_b;
            end else begin
                o_vga_active  <= text_vga_active_video;
                o_vga_h_pulse <= text_vga_h_sync;
                o_vga_h_blank <= text_vga_h_blank;
                o_vga_v_pulse <= text_vga_v_sync;
                o_vga_v_blank <= text_vga_v_blank;
                o_vga_r       <= text_vga_r;
                o_vga_g       <= text_vga_g;
                o_vga_b       <= text_vga_b;
            end
        end
        if (~vrst_n) begin
            vga_video_ctrl0 <= 0;
            vga_video_ctrl1 <= 0;
        end
    end

    // BUS
    reg [7:0] int_pending_next;
    always @(*) begin
        cpu_bus_dout = ({8{bus_main_ram_sel}} & main_ram_out) |
                       ({8{bus_main2_ram_sel}} & main2_ram_out) |
                       ({8{bus_priv_ram_sel}} & priv_ram_out) |
                       ({8{bus_vga_ram_sel}}  & vga_ram_out) |
                       ({8{bus_mmio_sel}}     & mmio_out) |
                       ({8{bus_rom_sel}}      & rom_out);

        sbus_dout = ({8{sbus_main_ram_sel}} & smain_ram_out) |
                        ({8{sbus_main2_ram_sel}} & smain2_ram_out) |
                        ({8{sbus_mmio_sel}}     & smmio_out) |
                        ({8{sbus_priv_ram_sel}} & spriv_ram_out);

        int_pending_next = 8'h00;
        int_pending_next[INT_UART_RX_READY]  = ~latched_uart[2] & latched_uart[1];
        int_pending_next[INT_TIMER]          = (timer_counter == 0) ? 1'b1 : 1'b0;
        int_pending_next[INT_VGA_VSYNC]      = ~vga_vsync_l[2] & vga_vsync_l[1];
        int_pending_next[INT_VGA_HSYNC]      = ~vga_hsync_l[2] & vga_hsync_l[1];
        int_pending_next[INT_CORE2_DOORBELL] = scpu_phase & sbus_mmio_sel & scpu_bus_wr_en & (smmio_addr == CORE2_MMIO_DOORBELL ? 1'b1 : 1'b0);
        int_pending_next[INT_DMA]            = dma_done;

        dma_ctrl_reg = { 6'b0, int_pending[INT_DMA] | dma_done, dma_idle };
    end

    // Combinational MMIO read mux (avoids 1-cycle zeroing)
    always @(*) begin
        case (mmio_addr)
            MMIO_UART_DATA:         mmio_out = uart_rx_byte;
            MMIO_UART_STATUS:       mmio_out = {uart_tx_fifo_empty, uart_tx_fifo_full, 5'b0, latched_uart[2]};
            MMIO_GPIO_DATA0, MMIO_GPIO_DATA0_W1T, MMIO_GPIO_DATA0_W1S, MMIO_GPIO_DATA0_W1C: mmio_out = gpio_in[7:0];
            MMIO_GPIO_DATA1, MMIO_GPIO_DATA1_W1T, MMIO_GPIO_DATA1_W1S, MMIO_GPIO_DATA1_W1C: mmio_out = gpio_in[15:8];
            MMIO_GPIO_DATA2, MMIO_GPIO_DATA2_W1T, MMIO_GPIO_DATA2_W1S, MMIO_GPIO_DATA2_W1C: mmio_out = gpio_in[23:16];
            MMIO_GPIO_DATA3, MMIO_GPIO_DATA3_W1T, MMIO_GPIO_DATA3_W1S, MMIO_GPIO_DATA3_W1C: mmio_out = gpio_in[31:24];
            MMIO_GPIO_DIR0,  MMIO_GPIO_DIR0_W1T,  MMIO_GPIO_DIR0_W1S,  MMIO_GPIO_DIR0_W1C:  mmio_out = gpio_oe[7:0];
            MMIO_GPIO_DIR1,  MMIO_GPIO_DIR1_W1T,  MMIO_GPIO_DIR1_W1S,  MMIO_GPIO_DIR1_W1C:  mmio_out = gpio_oe[15:8];
            MMIO_GPIO_DIR2,  MMIO_GPIO_DIR2_W1T,  MMIO_GPIO_DIR2_W1S,  MMIO_GPIO_DIR2_W1C:  mmio_out = gpio_oe[23:16];
            MMIO_GPIO_DIR3,  MMIO_GPIO_DIR3_W1T,  MMIO_GPIO_DIR3_W1S,  MMIO_GPIO_DIR3_W1C:  mmio_out = gpio_oe[31:24];
            MMIO_INT_ENABLE:        mmio_out = int_enable;
            MMIO_INT_PENDING:       mmio_out = int_pending;
            MMIO_TIMER_LO:          mmio_out = timer_reload[7:0];
            MMIO_TIMER_HI:          mmio_out = timer_reload[15:8];
            MMIO_VIDEO_CTRL:        mmio_out = video_ctrl;
            MMIO_TILE_ADDR_LO:      mmio_out = tile_addr[7:0];
            MMIO_TILE_ADDR_HI:      mmio_out = tile_addr[15:8];
            MMIO_TILE_ADDR_STRIDE:  mmio_out = tile_stride;
            MMIO_TILE_DATA:         mmio_out = tile_data_out;
            MMIO_SCPU_CTRL:         mmio_out = {3'b0, DUALCORE_MMIO, DUALCORE, scpu_ctrl[2:0]};

            MMIO_DMA_SRCHI:         mmio_out = dma_src_addr[15:8];
            MMIO_DMA_SRCLO:         mmio_out = dma_src_addr[7:0];
            MMIO_DMA_DSTHI:         mmio_out = dma_dst_addr[15:8];
            MMIO_DMA_DSTLO:         mmio_out = dma_dst_addr[7:0];
            MMIO_DMA_LENHI:         mmio_out = dma_cmd_len[15:8];
            MMIO_DMA_LENLO:         mmio_out = dma_cmd_len[7:0];
            MMIO_DMA_SRC_STRIDE:    mmio_out = dma_src_stride;
            MMIO_DMA_DST_STRIDE:    mmio_out = dma_dst_stride;
            MMIO_DMA_CTRL:          mmio_out = dma_ctrl_reg;

            default:                mmio_out = 8'h00;
        endcase

        smmio_out = 0;
        if (DUALCORE_MMIO) begin
            case (smmio_addr)
                MMIO_UART_DATA:         smmio_out = uart_rx_byte;
                MMIO_UART_STATUS:       smmio_out = {uart_tx_fifo_empty, uart_tx_fifo_full, 5'b0, latched_uart[2]};
                MMIO_GPIO_DATA0, MMIO_GPIO_DATA0_W1T, MMIO_GPIO_DATA0_W1S, MMIO_GPIO_DATA0_W1C: smmio_out = gpio_in[7:0];
                MMIO_GPIO_DATA1, MMIO_GPIO_DATA1_W1T, MMIO_GPIO_DATA1_W1S, MMIO_GPIO_DATA1_W1C: smmio_out = gpio_in[15:8];
                MMIO_GPIO_DATA2, MMIO_GPIO_DATA2_W1T, MMIO_GPIO_DATA2_W1S, MMIO_GPIO_DATA2_W1C: smmio_out = gpio_in[23:16];
                MMIO_GPIO_DATA3, MMIO_GPIO_DATA3_W1T, MMIO_GPIO_DATA3_W1S, MMIO_GPIO_DATA3_W1C: smmio_out = gpio_in[31:24];
                MMIO_GPIO_DIR0,  MMIO_GPIO_DIR0_W1T,  MMIO_GPIO_DIR0_W1S,  MMIO_GPIO_DIR0_W1C:  smmio_out = gpio_oe[7:0];
                MMIO_GPIO_DIR1,  MMIO_GPIO_DIR1_W1T,  MMIO_GPIO_DIR1_W1S,  MMIO_GPIO_DIR1_W1C:  smmio_out = gpio_oe[15:8];
                MMIO_GPIO_DIR2,  MMIO_GPIO_DIR2_W1T,  MMIO_GPIO_DIR2_W1S,  MMIO_GPIO_DIR2_W1C:  smmio_out = gpio_oe[23:16];
                MMIO_GPIO_DIR3,  MMIO_GPIO_DIR3_W1T,  MMIO_GPIO_DIR3_W1S,  MMIO_GPIO_DIR3_W1C:  smmio_out = gpio_oe[31:24];
                MMIO_INT_ENABLE:        smmio_out = int_enable;
                MMIO_INT_PENDING:       smmio_out = int_pending;
                MMIO_TIMER_LO:          smmio_out = timer_reload[7:0];
                MMIO_TIMER_HI:          smmio_out = timer_reload[15:8];
                MMIO_VIDEO_CTRL:        smmio_out = video_ctrl;
                MMIO_TILE_ADDR_LO:      smmio_out = tile_addr[7:0];
                MMIO_TILE_ADDR_HI:      smmio_out = tile_addr[15:8];
                MMIO_TILE_ADDR_STRIDE:  smmio_out = tile_stride;
                MMIO_TILE_DATA:         smmio_out = tile_data_out;
                MMIO_SCPU_CTRL:         smmio_out = {3'b0, DUALCORE_MMIO, DUALCORE, scpu_ctrl[2:0]};
                default:                smmio_out = 8'h00;
            endcase
        end

    end

    // BUS fabric
    reg [1:0] handoff_state;
    reg       handoff_target;

    localparam
        HANDOFF_STATE_SYNC = 0, // sync to scpu_phase == 1
        HANDOFF_STATE_WAIT = 1, // wait for done signal from corresponding target
        HANDOFF_STATE_REST = 2; // assert RDY on 2nd cpu

    always @(posedge cpu_clk) begin
        dma_go <= 1'b0;

        // run handoff FSM for 2nd port on BUS
        case (handoff_state)
            HANDOFF_STATE_REST: begin
                scpu_rdy <= 1'b1;
                sbus_sel <= 0;
            end
            HANDOFF_STATE_SYNC: begin
                // wait for scpu_phase == 1
                if (scpu_phase) begin
                    scpu_rdy      <= 1'b0;
                    sbus_sel      <= handoff_target;
                    handoff_state <= HANDOFF_STATE_WAIT;
                    case (handoff_target)
                        1: begin
                            dma_go <= 1'b1;
                        end
                    endcase
                end
            end
            HANDOFF_STATE_WAIT: begin
                // wait for done
                case (handoff_target)
                    1: begin
                        if (dma_done) begin
                            sbus_sel      <= 0;
                            handoff_state <= HANDOFF_STATE_REST;
                        end
                    end
                endcase
            end
        endcase

        uart_tx_start <= 1'b0;
        uart_rx_read  <= 1'b0;
        latched_uart  <= {latched_uart[2] | latched_uart[1], latched_uart[0], 1'b0};
        cpu_irq_n     <= ~|(int_enable & int_pending);

        // post increment address on write to match addressing behaviour of
        // reading from tile memory
        if (tile_wr_en) begin
            tile_wr_en <= 1'b0;
            tile_addr  <= tile_addr + tile_stride;
        end

        if (latched_uart == 3'b000 && uart_rx_ready) begin
            uart_rx_read  <= 1'b1;
            latched_uart  <= 3'b001;
        end

        // handle VGA V/H sync ints
        vga_vsync_l <= {vga_vsync_l[1:0], o_vga_v_blank};
        vga_hsync_l <= {vga_hsync_l[1:0], o_vga_h_blank};

        // next pending
        int_pending <= int_pending | int_pending_next;

        if (DUALCORE_MMIO & sbus_phase) begin
            // handle Core2 MMIO
            if (sbus_mmio_sel) begin                                            // core2 can access MMIO only when core1 isn't
                if (sbus_wr_en_l) begin // CPU writes
                    case (smmio_addr)
                    MMIO_UART_DATA: begin
                        // writing to UART
                        if (~uart_tx_fifo_full) begin
                            uart_tx_start   <= 1'b1;
                            uart_tx_data_in <= sbus_din_l;
                        end
                    end
                    MMIO_GPIO_DATA0:     gpio_out[7:0]   <= sbus_din_l;
                    MMIO_GPIO_DATA1:     gpio_out[15:8]  <= sbus_din_l;
                    MMIO_GPIO_DATA2:     gpio_out[23:16] <= sbus_din_l;
                    MMIO_GPIO_DATA3:     gpio_out[31:24] <= sbus_din_l;
                    MMIO_GPIO_DATA0_W1C: gpio_out[7:0]   <= gpio_out[7:0] & ~sbus_din_l;
                    MMIO_GPIO_DATA1_W1C: gpio_out[15:8]  <= gpio_out[15:8] & ~sbus_din_l;
                    MMIO_GPIO_DATA2_W1C: gpio_out[23:16] <= gpio_out[23:16] & ~sbus_din_l;
                    MMIO_GPIO_DATA3_W1C: gpio_out[31:24] <= gpio_out[31:24] & ~sbus_din_l;
                    MMIO_GPIO_DATA0_W1S: gpio_out[7:0]   <= gpio_out[7:0] | sbus_din_l;
                    MMIO_GPIO_DATA1_W1S: gpio_out[15:8]  <= gpio_out[15:8] | sbus_din_l;
                    MMIO_GPIO_DATA2_W1S: gpio_out[23:16] <= gpio_out[23:16] | sbus_din_l;
                    MMIO_GPIO_DATA3_W1S: gpio_out[31:24] <= gpio_out[31:24] | sbus_din_l;
                    MMIO_GPIO_DATA0_W1T: gpio_out[7:0]   <= gpio_out[7:0] ^ sbus_din_l;
                    MMIO_GPIO_DATA1_W1T: gpio_out[15:8]  <= gpio_out[15:8] ^ sbus_din_l;
                    MMIO_GPIO_DATA2_W1T: gpio_out[23:16] <= gpio_out[23:16] ^ sbus_din_l;
                    MMIO_GPIO_DATA3_W1T: gpio_out[31:24] <= gpio_out[31:24] ^ sbus_din_l;
                    MMIO_GPIO_DIR0:      gpio_oe[7:0]   <= sbus_din_l;
                    MMIO_GPIO_DIR1:      gpio_oe[15:8]  <= sbus_din_l;
                    MMIO_GPIO_DIR2:      gpio_oe[23:16] <= sbus_din_l;
                    MMIO_GPIO_DIR3:      gpio_oe[31:24] <= sbus_din_l; 
                    MMIO_GPIO_DIR0_W1C:  gpio_oe[7:0]   <= gpio_oe[7:0] & ~sbus_din_l;
                    MMIO_GPIO_DIR1_W1C:  gpio_oe[15:8]  <= gpio_oe[15:8] & ~sbus_din_l;
                    MMIO_GPIO_DIR2_W1C:  gpio_oe[23:16] <= gpio_oe[23:16] & ~sbus_din_l;
                    MMIO_GPIO_DIR3_W1C:  gpio_oe[31:24] <= gpio_oe[31:24] & ~sbus_din_l; 
                    MMIO_GPIO_DIR0_W1S:  gpio_oe[7:0]   <= gpio_oe[7:0] | sbus_din_l;
                    MMIO_GPIO_DIR1_W1S:  gpio_oe[15:8]  <= gpio_oe[15:8] | sbus_din_l;
                    MMIO_GPIO_DIR2_W1S:  gpio_oe[23:16] <= gpio_oe[23:16] | sbus_din_l;
                    MMIO_GPIO_DIR3_W1S:  gpio_oe[31:24] <= gpio_oe[31:24] | sbus_din_l; 
                    MMIO_GPIO_DIR0_W1T:  gpio_oe[7:0]   <= gpio_oe[7:0] ^ sbus_din_l;
                    MMIO_GPIO_DIR1_W1T:  gpio_oe[15:8]  <= gpio_oe[15:8] ^ sbus_din_l;
                    MMIO_GPIO_DIR2_W1T:  gpio_oe[23:16] <= gpio_oe[23:16] ^ sbus_din_l;
                    MMIO_GPIO_DIR3_W1T:  gpio_oe[31:24] <= gpio_oe[31:24] ^ sbus_din_l; 
                    MMIO_INT_ENABLE:     int_enable     <= sbus_din_l;
                    MMIO_INT_PENDING:    int_pending    <= (int_pending & ~sbus_din_l) | int_pending_next;
                    MMIO_TIMER_LO:       timer_reload[7:0]      <= sbus_din_l;
                    MMIO_TIMER_HI: begin
                        timer_reload[15:8]     <= sbus_din_l;
                        timer_counter          <= {sbus_din, timer_reload[7:0]};
                        int_pending[INT_TIMER] <= 1'b0;
                    end
                    MMIO_VIDEO_CTRL:       video_ctrl      <= sbus_din_l;
                    MMIO_TILE_ADDR_LO:     tile_addr[7:0]  <= sbus_din_l;
                    MMIO_TILE_ADDR_HI:     tile_addr[15:8] <= sbus_din_l;
                    MMIO_TILE_ADDR_STRIDE: tile_stride     <= sbus_din_l;
                    MMIO_TILE_DATA: begin
                        tile_data_in <= sbus_din_l;
                        tile_wr_en   <= 1'b1;
                    end
                    MMIO_SCPU_CTRL:        scpu_ctrl[2:0]  <= sbus_din_l[2:0];
                    endcase
                end else if (sbus_oe_l) begin // CPU reads
                    case (smmio_addr)
                    MMIO_UART_DATA: begin
                        if (latched_uart[2]) begin
                            latched_uart <= 3'b000;
                        end
                    end
                    MMIO_TILE_DATA: begin
                        tile_addr       <= tile_addr + tile_stride;
                    end
                    endcase
                end
            end // Core2 MMIO
        end

        if (cpu_phase) begin
            // timer counter
            timer_counter <= timer_counter - 1'b1;
            if (timer_counter == 0) begin
                timer_counter <= timer_reload;
            end

            // handle Core1 MMIO
            if (bus_mmio_sel) begin
                if (cpu_bus_wr_en_l) begin // CPU writes
                    case (mmio_addr)
                    MMIO_UART_DATA: begin
                        // writing to UART
                        if (~uart_tx_fifo_full) begin
                            uart_tx_start   <= 1'b1;
                            uart_tx_data_in <= cpu_bus_din_l;
                        end
                    end
                    MMIO_GPIO_DATA0:     gpio_out[7:0]   <= cpu_bus_din_l;
                    MMIO_GPIO_DATA1:     gpio_out[15:8]  <= cpu_bus_din_l;
                    MMIO_GPIO_DATA2:     gpio_out[23:16] <= cpu_bus_din_l;
                    MMIO_GPIO_DATA3:     gpio_out[31:24] <= cpu_bus_din_l;
                    MMIO_GPIO_DATA0_W1C: gpio_out[7:0]   <= gpio_out[7:0] & ~cpu_bus_din_l;
                    MMIO_GPIO_DATA1_W1C: gpio_out[15:8]  <= gpio_out[15:8] & ~cpu_bus_din_l;
                    MMIO_GPIO_DATA2_W1C: gpio_out[23:16] <= gpio_out[23:16] & ~cpu_bus_din_l;
                    MMIO_GPIO_DATA3_W1C: gpio_out[31:24] <= gpio_out[31:24] & ~cpu_bus_din_l;
                    MMIO_GPIO_DATA0_W1S: gpio_out[7:0]   <= gpio_out[7:0] | cpu_bus_din_l;
                    MMIO_GPIO_DATA1_W1S: gpio_out[15:8]  <= gpio_out[15:8] | cpu_bus_din_l;
                    MMIO_GPIO_DATA2_W1S: gpio_out[23:16] <= gpio_out[23:16] | cpu_bus_din_l;
                    MMIO_GPIO_DATA3_W1S: gpio_out[31:24] <= gpio_out[31:24] | cpu_bus_din_l;
                    MMIO_GPIO_DATA0_W1T: gpio_out[7:0]   <= gpio_out[7:0] ^ cpu_bus_din_l;
                    MMIO_GPIO_DATA1_W1T: gpio_out[15:8]  <= gpio_out[15:8] ^ cpu_bus_din_l;
                    MMIO_GPIO_DATA2_W1T: gpio_out[23:16] <= gpio_out[23:16] ^ cpu_bus_din_l;
                    MMIO_GPIO_DATA3_W1T: gpio_out[31:24] <= gpio_out[31:24] ^ cpu_bus_din_l;
                    MMIO_GPIO_DIR0:      gpio_oe[7:0]   <= cpu_bus_din_l;
                    MMIO_GPIO_DIR1:      gpio_oe[15:8]  <= cpu_bus_din_l;
                    MMIO_GPIO_DIR2:      gpio_oe[23:16] <= cpu_bus_din_l;
                    MMIO_GPIO_DIR3:      gpio_oe[31:24] <= cpu_bus_din_l; 
                    MMIO_GPIO_DIR0_W1C:  gpio_oe[7:0]   <= gpio_oe[7:0] & ~cpu_bus_din_l;
                    MMIO_GPIO_DIR1_W1C:  gpio_oe[15:8]  <= gpio_oe[15:8] & ~cpu_bus_din_l;
                    MMIO_GPIO_DIR2_W1C:  gpio_oe[23:16] <= gpio_oe[23:16] & ~cpu_bus_din_l;
                    MMIO_GPIO_DIR3_W1C:  gpio_oe[31:24] <= gpio_oe[31:24] & ~cpu_bus_din_l; 
                    MMIO_GPIO_DIR0_W1S:  gpio_oe[7:0]   <= gpio_oe[7:0] | cpu_bus_din_l;
                    MMIO_GPIO_DIR1_W1S:  gpio_oe[15:8]  <= gpio_oe[15:8] | cpu_bus_din_l;
                    MMIO_GPIO_DIR2_W1S:  gpio_oe[23:16] <= gpio_oe[23:16] | cpu_bus_din_l;
                    MMIO_GPIO_DIR3_W1S:  gpio_oe[31:24] <= gpio_oe[31:24] | cpu_bus_din_l; 
                    MMIO_GPIO_DIR0_W1T:  gpio_oe[7:0]   <= gpio_oe[7:0] ^ cpu_bus_din_l;
                    MMIO_GPIO_DIR1_W1T:  gpio_oe[15:8]  <= gpio_oe[15:8] ^ cpu_bus_din_l;
                    MMIO_GPIO_DIR2_W1T:  gpio_oe[23:16] <= gpio_oe[23:16] ^ cpu_bus_din_l;
                    MMIO_GPIO_DIR3_W1T:  gpio_oe[31:24] <= gpio_oe[31:24] ^ cpu_bus_din_l; 
                    MMIO_INT_ENABLE:     int_enable     <= cpu_bus_din_l;
                    MMIO_INT_PENDING:    int_pending    <= (int_pending & ~cpu_bus_din_l) | int_pending_next;
                    MMIO_TIMER_LO:       timer_reload[7:0]      <= cpu_bus_din_l;
                    MMIO_TIMER_HI: begin
                        timer_reload[15:8]     <= cpu_bus_din_l;
                        timer_counter          <= {cpu_bus_din, timer_reload[7:0]};
                        int_pending[INT_TIMER] <= 1'b0;
                    end
                    MMIO_VIDEO_CTRL:       video_ctrl      <= cpu_bus_din_l;
                    MMIO_TILE_ADDR_LO:     tile_addr[7:0]  <= cpu_bus_din_l;
                    MMIO_TILE_ADDR_HI:     tile_addr[15:8] <= cpu_bus_din_l;
                    MMIO_TILE_ADDR_STRIDE: tile_stride     <= cpu_bus_din_l;
                    MMIO_TILE_DATA: begin
                        tile_data_in <= cpu_bus_din_l;
                        tile_wr_en   <= 1'b1;
                    end
                    MMIO_SCPU_CTRL:        scpu_ctrl[2:0]     <= cpu_bus_din_l[2:0];
                    MMIO_DMA_SRCHI:        dma_src_addr[15:8] <= cpu_bus_din_l;
                    MMIO_DMA_SRCLO:        dma_src_addr[7:0]  <= cpu_bus_din_l;
                    MMIO_DMA_DSTHI:        dma_dst_addr[15:8] <= cpu_bus_din_l;
                    MMIO_DMA_DSTLO:        dma_dst_addr[7:0]  <= cpu_bus_din_l;
                    MMIO_DMA_LENHI:        dma_cmd_len[15:8]  <= cpu_bus_din_l;
                    MMIO_DMA_LENLO:        dma_cmd_len[7:0]   <= cpu_bus_din_l;
                    MMIO_DMA_SRC_STRIDE:   dma_src_stride     <= cpu_bus_din_l;
                    MMIO_DMA_DST_STRIDE:   dma_dst_stride     <= cpu_bus_din_l;
                    MMIO_DMA_CTRL: begin
                        if (handoff_state == HANDOFF_STATE_REST && dma_idle) begin
                            handoff_state  <= HANDOFF_STATE_SYNC;
                            handoff_target <= 1; // DMA
                            dma_ctrl       <= cpu_bus_din_l;
                        end
                    end

                    endcase
                end else if (cpu_bus_oe_l) begin // CPU reads
                    case (mmio_addr)
                    MMIO_UART_DATA: begin
                        if (latched_uart[2]) begin
                            latched_uart <= 3'b000;
                        end
                    end
                    MMIO_TILE_DATA: begin
                        tile_addr       <= tile_addr + tile_stride;
                    end
                    endcase
                end
            end // Core1 MMIO
        end

        if (~rst_n) begin
            cpu_irq_n       <= 1'b1;
            cpu_nmi_n       <= 1'b1;
            gpio_oe         <= 32'h00000000;
            gpio_out        <= 32'hFFFFFFFF;
            latched_uart    <= 3'b000;
            int_enable      <= 8'h00;
            int_pending     <= 8'h00;
            timer_reload    <= 0;
            timer_counter   <= 0;
            video_ctrl      <= 8'h00;
            tile_wr_en      <= 1'b0;
            tile_stride     <= 8'h01;
            tile_addr       <= 16'h0000;
            tile_data_in    <= 8'h00;
            uart_tx_start   <= 1'b0;
            uart_rx_read    <= 1'b0;
            scpu_ctrl       <= 8'b0000_0110; // start in reset
            scpu_rdy        <= 1'b1;         // 2nd CPU is ready
            sbus_sel        <= 0;            // 2nd port of BUS maps to 2nd CPU by default
            dma_go          <= 1'b0;
            dma_src_stride  <= 1;
            dma_dst_stride  <= 1;
            handoff_state   <= HANDOFF_STATE_REST;
        end
    end

endmodule

`include "cpu65c02/65c02_x2.v"
`include "comms/uart/rx_uart.v"
`include "comms/uart/tx_uart.v"
`include "comms/uart/uart.v"
`include "vga/blocks/textmode.v"
//`include "vga/blocks/tilemode.v"
`include "vga/blocks/tilemode_v2.v"