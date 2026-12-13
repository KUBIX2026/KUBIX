// Este módulo busca solo crear una interrupción cuando el estado de los
// botones cambia unicamente, no en cada iteración.
//
// Si quiero que solo se active por interrupts cuando el estado cambia, no
// necesito done a nivel de CPU.


module peripheral_nes #(
  parameter CLK_FREQ  = 27_000_000,
  parameter PERIOD_US = 5000,
  parameter HALF_US  = 200             
) (
  input             clk,
  input             reset,
  input      [15:0] d_in,
  input             cs,
  input      [4:0]  addr,
  input             rd,
  input             wr,
  output reg [31:0] d_out,

  output            nes_latch,
  output            nes_clock,
  input             nes_data,

  output            interrupt_request,

  // estado de los botones para el multijugador SIO
  output     [7:0]  buttons_out
);

  reg  [1:0] dat_sync = 2'b11;
  reg  [7:0] buttons_q = 8'd0;
  reg        irq_pending = 1'b0;

  wire       start_read;
  wire       ready;
  wire [7:0] buttons;
  wire       rst_n = ~reset;

  wire       buttons_changed = ready && (buttons != buttons_q);
  wire       cpu_reads_buttons = cs && rd && (addr == 5'h10); 

  always @(posedge clk) dat_sync <= {dat_sync[0], nes_data};

  always @(posedge clk) begin
    if (reset) begin
      buttons_q   <= 8'd0;
      irq_pending <= 1'b0;
    end else begin
      if (buttons_changed) begin
        buttons_q   <= buttons;
        irq_pending <= 1'b1;             
      end else if (cpu_reads_buttons) begin
        irq_pending <= 1'b0;             
      end
    end
  end

  always @(posedge clk) begin
    if (reset)
      d_out <= 32'b0;
    else if (cs && (addr == 5'h10))
      d_out <= {24'b0, buttons_q};
    else if (cs)
      d_out <= 32'b0;
  end

  assign interrupt_request = irq_pending;
  assign buttons_out = buttons_q;

  poll_timer #(.CLK_HZ(CLK_FREQ), .PERIOD_US(PERIOD_US)) u_poll (
    .clk_in     (clk),
    .rst_n      (rst_n),
    .start_read (start_read)
  );

  nes_driver #(.CLK_FREQ(CLK_FREQ), .HALF_US(HALF_US)) nes_0 (
    .clk_in     (clk),
    .rst_n      (rst_n),
    .start_read (start_read),
    .data       (dat_sync[1]),
    .latch      (nes_latch),
    .clock      (nes_clock),
    .ready      (ready),
    .buttons    (buttons)
  );

endmodule
