// control_boot: FSM de ARRANQUE para la Flash como memoria del sistema.
//
// Diferencia con control.v (periferico): NO sostiene 'done' 29 ciclos.
// El CPU en arranque pide una instruccion, la recibe y pide la siguiente
// de inmediato; una espera larga lo descarrila. Aqui el "listo" (ready) es
// un pulso de 1 ciclo y la FSM vuelve a IDLE enseguida, lista para el
// proximo fetch.
//
//   IDLE  : espera init (por NIVEL). Si init=1 -> RUN.
//   RUN   : start=1, lee los 32 bits. Cuando info_ready=1 -> READY.
//   READY : ready=1 UN ciclo (dato listo), vuelve a IDLE de inmediato.
//
// init se detecta por NIVEL (como el patron del profe), pero sin contador.

module control_boot (
    input  wire clk,
    input  wire init,        // orden de leer (por nivel)
    input  wire info_ready,  // los 32 bits ya llegaron
    output reg  start,       // activa el datapath
    output reg  ready        // pulso de 1 ciclo: dato listo
);

    localparam [1:0] S_IDLE  = 2'd0,
                     S_RUN   = 2'd1,
                     S_READY = 2'd2;

    reg [1:0] estado;

    initial begin
        estado = S_IDLE;
        start  = 1'b0;
        ready  = 1'b0;
    end

    always @(posedge clk) begin
        case (estado)
            S_IDLE: begin
                start <= 1'b0;
                ready <= 1'b0;
                if (init) estado <= S_RUN;   // init por NIVEL
            end
            S_RUN: begin
                start <= 1'b1;
                ready <= 1'b0;
                if (info_ready) estado <= S_READY;
            end
            S_READY: begin
                start <= 1'b0;               // suelta el datapath
                ready <= 1'b1;               // pulso de 1 ciclo
                estado <= S_IDLE;            // vuelve YA (sin contador)
            end
            default: estado <= S_IDLE;
        endcase
    end

endmodule
