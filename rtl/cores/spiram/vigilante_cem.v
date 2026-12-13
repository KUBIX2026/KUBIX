`timescale 1ns/1ps
`default_nettype none
// =============================================================================
// vigilante_cem.v
// Bloque B3 (VIGILANTE_CEM) · Diagrama de estados E3_VIGILANTE_CEM
// Funcional 3_VIGILANTE_CEM
// Proceso concurrente P3: cuenta los ciclos que CE# lleva en bajo y avisa con
// t_cem = 1 al llegar a T_CEM_LIM, para que PAUSA_CEM libere la memoria antes
// de tCEM. ce_n_o = 1 tiene prioridad y vuelve a reposo desde cualquier estado.
// =============================================================================
module vigilante_cem #(
    parameter T_CEM_LIM = 88            // ciclos de clk (3,26 us a 27 MHz)
) (
    input  wire clk,
    input  wire reset,
    input  wire ce_n_o,                 // <- registro ce_n_o
    output wire t_cem                   // -> PAUSA_CEM
);
    // ------------------------------------------------------------------ datapath
    reg  [6:0] cem_cnt;                 // contador cem_cnt (7 bits)
    wire       z_cem;                   // comparador cem_cnt == T_CEM_LIM ?
    wire       cem_clr, cem_inc;

    assign z_cem = (cem_cnt == T_CEM_LIM);

    always @(posedge clk) begin
        if (reset)        cem_cnt <= 7'd0;
        else if (cem_clr) cem_cnt <= 7'd0;           // cem_cnt = 0
        else if (cem_inc) cem_cnt <= cem_cnt + 7'd1; // caja cem_cnt ++
    end

    // ---------------------------------------------------- CTRL_VIGILANTE (E3)
    localparam V_REPOSO = 2'd0,
               V_CUENTA = 2'd1,
               V_LIMITE = 2'd2;
    reg [1:0] estado;

    always @(posedge clk) begin
        if (reset)
            estado <= V_REPOSO;
        else case (estado)
            V_REPOSO: if (!ce_n_o)    estado <= V_CUENTA;   // rombo ce_n_o == 1 ?
            V_CUENTA: if (ce_n_o)     estado <= V_REPOSO;
                      else if (z_cem) estado <= V_LIMITE;   // rombo cem_cnt == T_CEM_LIM ?
            V_LIMITE: if (ce_n_o)     estado <= V_REPOSO;
            default:                  estado <= V_REPOSO;
        endcase
    end

    // Salidas de Moore
    assign cem_clr = (estado == V_REPOSO);
    assign cem_inc = (estado == V_CUENTA);
    assign t_cem   = (estado == V_LIMITE);

endmodule
`default_nettype wire
