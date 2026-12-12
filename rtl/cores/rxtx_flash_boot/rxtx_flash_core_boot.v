// rxtx_flash_core_boot: nucleo de la Flash para ARRANQUE.
//
// Es el mismo datapath probado (tx32/rx32/contadores/compa) pero con la FSM
// de arranque (control_boot): sin 'done' sostenido, con 'ready' de 1 ciclo,
// para servir fetch de instrucciones consecutivos.
//
// Entrega el dato CRUDO (info_raw). El shift >>1 y el swizzle se hacen en el
// envoltorio (rxtx_flash_boot), porque dependen de la Flash fisica.

module rxtx_flash_core_boot (
    input  wire        clk,
    input  wire        init,
    input  wire [23:0] dato,
    output wire [31:0] info_raw,   // dato crudo (32 bits recibidos)
    output wire        ready,      // pulso 1 ciclo: dato listo
    output wire        MOSI,
    output wire        SCLK,
    output wire        CS,
    input  wire        MISO
);

    wire start;
    wire [5:0] q_env, q_rec;
    wire env_eq, env_gt, env_lt;
    wire rec_eq, rec_gt, rec_lt;

    wire [31:0] cmd_addr = {8'h03, dato};

    // ciclo de preparacion: carga el comando antes de pulsar SCLK.
    reg cargado;
    always @(posedge clk) begin
        if (!start) cargado <= 1'b0;
        else        cargado <= 1'b1;
    end

    wire enviando    = cargado & (q_env < 6'd32);
    wire cont_env_en = cargado & (q_env < 6'd33);
    // ARRANQUE: la recepcion empieza UN tick antes que en el periferico
    // (q_env > 31 en vez de > 32). Asi captura el bit que el desfase de 1 bit
    // dejaba fuera, y el dato llega alineado SIN necesidad del shift >>1.
    wire recibiendo  = (q_env > 6'd31) & (q_rec < 6'd32);
    wire dato_listo  = (q_rec == 6'd32);

    wire tx_ld = start & ~cargado;
    wire tx_en = enviando;

    tx32 u_tx (
        .clk(clk), .ld(tx_ld), .en(tx_en),
        .din(cmd_addr), .mosi(MOSI)
    );

    cont_env u_cont_env (
        .clk(clk), .en(cont_env_en), .clr(~start), .q(q_env)
    );

    compa u_compa_env (
        .a(q_env), .a_lt_b(env_lt), .a_eq_b(env_eq), .a_gt_b(env_gt)
    );

    rx32 u_rx (
        .clk(clk), .en(recibiendo), .mr(~start),
        .miso(MISO), .q(info_raw)
    );

    cont_rec u_cont_rec (
        .clk(clk), .en(recibiendo), .clr(~start), .q(q_rec)
    );

    compa u_compa_rec (
        .a(q_rec), .a_lt_b(rec_lt), .a_eq_b(rec_eq), .a_gt_b(rec_gt)
    );

    // SCLK: invertido, con start y solo cuando ya cargo (reloj puro, regla del profe).
    assign SCLK = (~clk) & start & cargado;

    // CS activo en bajo.
    assign CS = (~start) | dato_listo;

    // FSM de ARRANQUE.
    control_boot u_control (
        .clk(clk), .init(init), .info_ready(dato_listo),
        .start(start), .ready(ready)
    );

endmodule
