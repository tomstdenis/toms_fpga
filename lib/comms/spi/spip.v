// SPI peripheral controller
`default_nettype none

module spip (
	input wire       clk,
	input wire       rst_n,
	
	output reg       ready,         // high the cycle mosi_byte is valid

	output reg [7:0] mosi_byte,		// byte from controller
	input wire [7:0] miso_byte,		// byte to send to controller
	
	input wire       cs_pin,
	input wire       sck_pin,
    input wire       mosi_pin,
	output reg       miso_pin
);

    reg [7:0] miso;
    reg [2:0] bitcnt;
    reg       fsmstate;
    reg       prev_sck;

    reg [1:0] cs_l;
    reg [1:0] sck_l;
    reg [1:0] mosi_l;

    localparam 
        FSM_IDLE     = 0,
        FSM_TRANSFER = 1;

    always @(posedge clk) begin
        cs_l     <= {cs_l[0], cs_pin};
        sck_l    <= {sck_l[0], sck_pin};
        mosi_l   <= {mosi_l[0], mosi_pin};
        prev_sck <= sck_l[1];
        ready    <= 1'b0;


        case (fsmstate)
            FSM_IDLE: begin
                if (~cs_l[1]) begin 
                    miso     <= {miso_byte[6:0], 1'b0};
                    miso_pin <= miso_byte[7];                                   // preload MISO pin with first bit
                    bitcnt   <= 7;
                    fsmstate <= FSM_TRANSFER;
                end
            end
            FSM_TRANSFER: begin
                if (~prev_sck & sck_l[1]) begin
                    // posedge of SCK
                    mosi_byte <= {mosi_byte[6:0], mosi_l[1]};
                    bitcnt    <= bitcnt - 1'b1;
                    if (bitcnt == 0) begin
                        ready  <= 1'b1;
                        bitcnt <= 7;
                    end
                end else if (prev_sck & ~sck_l[1]) begin
                    // negedge of SCK
                    miso_pin  <= miso[7];
                    miso      <= {miso[6:0], 1'b0};
                end else if (~sck_l[1] && bitcnt == 7) begin
                    // load next byte when SCK goes low, we must keep MISO
                    // stable while SCK is high
                    // haven't hit the first bit yet so latch the MISO byte
                    miso      <= {miso_byte[6:0], 1'b0};
                    miso_pin  <= miso_byte[7];
                end
                if (cs_l[1]) begin
                    // CS went high
                    fsmstate  <= FSM_IDLE;
                end
            end
        endcase

        if (~rst_n) begin
            cs_l      <= 2'b11;
            sck_l     <= 2'b00;
            mosi_l    <= 2'b00;
            prev_sck  <= 1'b1;
            mosi_byte <= 8'h00;
            miso      <= 8'h00;
            bitcnt    <= 7;
            fsmstate  <= FSM_IDLE;
            ready     <= 1'b0;
        end
    end
endmodule