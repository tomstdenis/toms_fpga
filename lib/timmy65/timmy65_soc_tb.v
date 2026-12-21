`default_nettype none
`timescale 1ns/1ps

module tb_timmy65_soc;
    // 10 MHz cpu_clk (100 ns period), 25 MHz vga_clk (40 ns period)
    reg vga_clk = 1'b0;
    reg cpu_clk = 1'b0;
    reg rst_n   = 1'b0;

    reg        uart_rx = 1'b1; // idle high
    wire       uart_tx;

    reg  [31:0] gpio_in = 8'hAA;
    wire [31:0] gpio_out;
    wire [31:0] gpio_oe;

    always #20 vga_clk = ~vga_clk;
    always #50 cpu_clk = ~cpu_clk;

    timmy65_soc #(
        .CPU_FREQ_KHZ(10_000),
        .UART_BAUD   (115_200)
    ) dut (
        .vga_clk (vga_clk),
        .cpu_clk (cpu_clk),
        .rst_n   (rst_n),
        .vrst_n  (rst_n),
        .uart_rx (uart_rx),
        .uart_tx (uart_tx),
        .gpio_in (gpio_in),
        .gpio_out(gpio_out),
        .gpio_oe (gpio_oe)
    );

    integer i;
    initial begin
        $dumpfile("timmy65_soc.fst");
        $dumpvars(0, tb_timmy65_soc);

        // Hold reset for 4 cpu_clk cycles so cpu_irq_n/cpu_nmi_n latch high
        rst_n = 1'b0;
        repeat (4) @(posedge cpu_clk);
        @(negedge cpu_clk);
        rst_n = 1'b1;

        // Run for X cpu_clk cycles
        for (i = 0; i < 100_000; i = i + 1) begin
            @(posedge cpu_clk);
        end

        $display("Done: t=%0t uart_tx=%b gpio_oe=%02h gpio_out=%02h",
                 $time, uart_tx, gpio_oe, gpio_out);
        $finish;
    end
endmodule
`include "timmy65_soc.v"