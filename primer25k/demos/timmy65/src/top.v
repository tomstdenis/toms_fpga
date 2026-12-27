`default_nettype none

// use double clocked variant?
`define CPU65C02_DUALCLOCK

// include TCI
`define CPU65C02_TCI

module timmy65
(
    input wire        clk,
    input wire        s1,
    input wire        uart_rx,
    output wire       uart_tx,

    output wire [3:0] vga_r,
    output wire [3:0] vga_g,
    output wire [3:0] vga_b,
    output wire       vga_h_pulse,
    output wire       vga_v_pulse,

    inout wire [31:0] gpio
);

    // PLL to generate CPU and VGA clocks
    wire vga_clk;
    wire cpu_clk;
    wire pll_out;
    wire pll_out2;

    TimmyPLL TickTock(
        .clkin(clk),
        .clkout0(pll_out),   // 20MHz
        .clkout1(vga_clk),   // 25MHz
        .clkout2(pll_out2)   // 10MHz
    );

`ifndef CPU65C02_DUALCLOCK
    // use the pll out2
    assign cpu_clk = pll_out2;
`else
    // use the pll out
    assign cpu_clk = pll_out;  
`endif


    reg [3:0] rst = 4'b0000;
    wire rst_n = rst[3];

    always @(posedge cpu_clk) begin
        rst <= {rst[2:0], ~s1};
    end

    reg [3:0] vrst = 4'b0000;
    wire vrst_n = vrst[3];

    always @(posedge vga_clk) begin
        vrst <= {vrst[2:0], ~s1};
    end

    // GPIO
    wire [31:0] gpio_out;
    wire [31:0] gpio_in;
    wire [31:0] gpio_oe;

    genvar i;
    generate
        for (i = 0; i < 32; i = i + 1) begin : gpio_inputs
            assign gpio[i] = gpio_oe[i] ? gpio_out[i] : 1'bz;
        end
    endgenerate
    assign gpio_in = gpio[31:0];

    timmy65_soc #(
        .TEXTMODE_CLK_REG(1'b0),
        .CPU_FREQ_KHZ(10_000)
    ) eightbit (
        .vga_clk(vga_clk), .cpu_clk(cpu_clk), .rst_n(rst_n), .vrst_n(vrst_n),
        .uart_tx(uart_tx), .uart_rx(uart_rx),
        .gpio_in(gpio_in), .gpio_out(gpio_out), .gpio_oe(gpio_oe),
        .o_vga_r(vga_r), .o_vga_g(vga_g), .o_vga_b(vga_b),
        .o_vga_v_pulse(vga_v_pulse), .o_vga_h_pulse(vga_h_pulse)
    );
endmodule

`include "timmy65/timmy65_soc.v"