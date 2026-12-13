// ---------------------------------------------------------------------------
// nes_driver.v  -  "Modulo Driver NES - internamente"
//
// Conecta los 4 bloques del diagrama:
//   FSM  <-> Timer (time_rst, time_done_clk, time_done_latch)
//   FSM  <-> Contador de bits (cnt_en, bits_done)
//   FSM  --> Registro de corrimiento (shift_en)
//
// Entradas : clk_in, rst_n, start_read, data
// Salidas  : latch, clock, ready, buttons[7:0]
// ---------------------------------------------------------------------------
module nes_driver #(
    parameter CLK_FREQ = 27_000_000,
    parameter HALF_US  = 200
)(
    input  wire       clk_in,
    input  wire       rst_n,
    input  wire       start_read,
    input  wire       data,

    output wire       latch,
    output wire       clock,
    output wire       ready,
    output wire [7:0] buttons
);
    wire time_rst, time_done_clk, time_done_latch;
    wire cnt_en, bits_done;
    wire shift_en;

    nes_fsm u_fsm (
        .clk_in          (clk_in),
        .rst_n           (rst_n),
        .start_read      (start_read),
        .time_done_clk   (time_done_clk),
        .time_done_latch (time_done_latch),
        .bits_done       (bits_done),
        .latch           (latch),
        .clock           (clock),
        .ready           (ready),
        .time_rst        (time_rst),
        .shift_en        (shift_en),
        .cnt_en          (cnt_en)
    );

    nes_timer #(.CLK_FREQ(CLK_FREQ), .HALF_US(HALF_US)) u_timer (
        .clk_in          (clk_in),
        .rst_n           (rst_n),
        .time_rst        (time_rst),
        .time_done_clk   (time_done_clk),
        .time_done_latch (time_done_latch)
    );

    nes_bit_counter u_cnt (
        .clk_in    (clk_in),
        .rst_n     (rst_n),
        .cnt_en    (cnt_en),
        .bits_done (bits_done)
    );

    nes_shift_reg u_shift (
        .clk_in   (clk_in),
        .rst_n    (rst_n),
        .shift_en (shift_en),
        .data     (data),
        .buttons  (buttons)
    );

endmodule
