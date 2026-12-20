`default_nettype none

module timmy65
(
    input wire clk,
    input wire uart_rx,
    output wire uart_tx,

    output reg [1:0] vga_r,
    output reg [1:0] vga_g,
    output reg [1:0] vga_b,
    output reg vga_h_pulse,
    output reg vga_v_pulse,

    inout wire [31:0] gpio
);

    // PLL to generate CPU and VGA clocks
    wire vga_clk;
    wire cpu_clk;

    TimmyPLL TickTock(
        .clkin(clk),
        .clkout0(cpu_clk),
        .clkout1(vga_clk)
    );

    reg [3:0] rst = 4'b0000;
    wire rst_n = rst[3];

    always @(posedge cpu_clk) begin
        rst <= {rst[2:0], 1'b1};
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

    timmy65_soc eightbit(
        .vga_clk(vga_clk), .cpu_clk(cpu_clk), .rst_n(rst_n),
        .uart_tx(uart_tx), .uart_rx(uart_rx),
        .gpio_in(gpio_in), .gpio_out(gpio_out), .gpio_oe(gpio_oe)
    );
        
endmodule

`include "timmy65/timmy65_soc.v"