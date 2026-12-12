// Un pulso de un ciclo cada TICK_CYCLES ciclos de CLK.
// TICK_CYCLES >= 2; ajustar a la frecuencia real de la FPGA.
module BIT_TICK_GEN #(parameter integer TICK_CYCLES = 10)(
    input wire CLK, RESET,
    output reg BIT_TICK
);
    localparam integer WIDTH = (TICK_CYCLES <= 2) ? 1 : $clog2(TICK_CYCLES);
    reg [WIDTH-1:0] CNT;
    always @(posedge CLK) begin
        if (RESET) begin CNT <= 0; BIT_TICK <= 0; end
        else if (CNT == TICK_CYCLES-1) begin CNT <= 0; BIT_TICK <= 1; end
        else begin CNT <= CNT + 1'b1; BIT_TICK <= 0; end
    end
endmodule
