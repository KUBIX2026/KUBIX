module peripheral_max7219 #(parameter integer TICK_CYCLES=10)(
    input wire clk, reset,
    input wire [31:0] d_in,
    input wire cs,
    input wire [4:0] addr,
    input wire rd, wr,
    output reg [31:0] d_out,
    output wire SDOUT, SCLK, CS
);
    localparam [1:0] INIT=0, IDLE=1, START=2, WAIT_TX=3;
    localparam [4:0] LO=0, HI=4, CONTROL=8, STATUS=12;
    reg [1:0] state;
    reg [31:0] data_lo, data_hi;
    reg [63:0] frame;
    reg done;
    wire init_start, init_done, done_tx, bit_tick;
    wire [63:0] init_data;
    wire busy = state != IDLE;
    wire start_tx = (state == INIT) ? init_start : (state == START);
    wire [63:0] data_tx = (state == INIT) ? init_data : frame;
    wire accept = cs && wr && addr == CONTROL && d_in[0] && !busy;

    BIT_TICK_GEN #(.TICK_CYCLES(TICK_CYCLES)) tick_gen
        (.CLK(clk), .RESET(reset), .BIT_TICK(bit_tick));
    SECUENCIADOR sec (.CLK(clk), .RESET(reset), .DONE_TX(done_tx),
        .START_TX(init_start), .DATA_TX(init_data), .DONE_SEQ(init_done));
    TX_SPI tx (.CLK(clk), .RESET(reset), .DATA_TX(data_tx),
        .START_TX(start_tx), .BIT_TICK(bit_tick), .SDOUT(SDOUT),
        .SCLK(SCLK), .CS(CS), .DONE_TX(done_tx));

    always @* begin
        d_out = 32'b0;
        if (cs && rd && addr == STATUS)
            d_out = {29'b0, done, init_done, busy};
    end
    always @(posedge clk) begin
        if (reset) begin
            state <= INIT;
            data_lo <= 0; data_hi <= 0; frame <= 0; done <= 0;
        end else begin
            if (cs && wr) begin
                case (addr)
                    LO: data_lo <= d_in;
                    HI: data_hi <= d_in;
                    default: ;
                endcase
            end
            case (state)
                INIT: if (init_done) state <= IDLE;
                IDLE: if (accept) begin
                    frame <= {data_hi, data_lo};
                    done <= 0;
                    state <= START;
                end
                START: state <= WAIT_TX;
                WAIT_TX: if (done_tx) begin
                    done <= 1;
                    state <= IDLE;
                end
                default: state <= INIT;
            endcase
        end
    end
endmodule
