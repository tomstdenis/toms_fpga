`default_nettype none

// use double clocked variant?
`define CPU65C02_DUALCLOCK

// Bring your own memories!
module timmy65_ram32k_if (
    input  wire        clk,
    input  wire [14:0] a_addr,
    input  wire [7:0]  a_din,
    input  wire        a_we,
    output wire [7:0]  a_dout,

    input  wire [14:0] b_addr,
    input  wire [7:0]  b_din,
    input  wire        b_we,
    output wire [7:0]  b_dout
);
    Gowin_32k_ram gowin_main_mem(
        .clka(clk), //input clka
        .reseta(1'b0), //input reseta
        .ocea(1'b1), //input ocea
        .cea(1'b1), //input cea
        .wrea(a_we), //input wrea
        .ada(a_addr), //input [14:0] ada
        .dina(a_din), //input [7:0] dina
        .douta(a_dout), //output [7:0] douta

        .clkb(clk), //input clkb
        .resetb(1'b0), //input resetb
        .oceb(1'b1), //input oceb
        .ceb(1'b1), //input ceb
        .wreb(b_we), //input wreb
        .adb(b_addr), //input [14:0] adb
        .dinb(b_din),//input [7:0] dinb
        .doutb(b_dout) //output [7:0] doutb
    );
endmodule

module timmy65_ram2k_if (
    input  wire        clk,
    input  wire [10:0] a_addr,
    input  wire [7:0]  a_din,
    input  wire        a_we,
    output wire [7:0]  a_dout,

    input  wire [10:0] b_addr,
    input  wire [7:0]  b_din,
    input  wire        b_we,
    output wire [7:0]  b_dout
);
    // Board/top-level provides dual-port 2KB BRAM instance here
    Gowin_2k_ram gowin_priv_mem(
        .clka(clk), //input clka
        .reseta(1'b0), //input reseta
        .ocea(1'b1), //input ocea
        .cea(1'b1), //input cea
        .wrea(a_we), //input wrea
        .ada(a_addr), //input [10:0] ada
        .dina(a_din), //input [7:0] dina
        .douta(a_dout), //output [7:0] douta

        .clkb(clk), //input clkb
        .resetb(1'b0), //input resetb
        .oceb(1'b1), //input oceb
        .ceb(1'b1), //input ceb
        .wreb(b_we), //input wreb
        .adb(b_addr), //input [10:0] adb
        .dinb(b_din), //input [7:0] dinb
        .doutb(b_dout) //output [7:0] doutb
    );
endmodule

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
    wire ram_clk;
    wire pll_out;
    wire pll_out2;
    wire pll_out3;
    TimmyPLL TickTock(
        .clkin(clk),
        .clkout0(pll_out),   // 20MHz
        .clkout1(vga_clk),   // 25MHz
        .clkout2(pll_out2),  // 10MHz
        .clkout3(pll_out3)   // 20MHz 90deg phase
    );

`ifndef CPU65C02_DUALCLOCK // this path isn't tested with the bram changes... but I don't care anyways
    // use the pll out2
    assign cpu_clk = pll_out2;
    assign ram_clk = pll_out2;
`else
    // use the pll out
    assign cpu_clk = pll_out;  
    assign ram_clk = pll_out3;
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
        .CPU_FREQ_KHZ(10_000),
        .CPU65C02_TCI(1'b1),
        .DUALCORE(1'b1)
    ) eightbit (
        .vga_clk(vga_clk), .cpu_clk(cpu_clk), .ram_clk(ram_clk), .rst_n(rst_n), .vrst_n(vrst_n),
        .uart_tx(uart_tx), .uart_rx(uart_rx),
        .gpio_in(gpio_in), .gpio_out(gpio_out), .gpio_oe(gpio_oe),
        .o_vga_r(vga_r), .o_vga_g(vga_g), .o_vga_b(vga_b),
        .o_vga_v_pulse(vga_v_pulse), .o_vga_h_pulse(vga_h_pulse)
    );
endmodule

`include "timmy65/timmy65_soc.v"