`timescale 1ns/1ps
// =============================================================================
// aps6404l_modelo.v  ·  SOLO SIMULACIÓN (no sintetizable)
// Modelo de comportamiento de la PSRAM APS6404L-3SQR para los testbenches.
//
// Comandos soportados
//   SPI (1 bit por ciclo en SIO0): 0x66 reset enable, 0x99 reset,
//                                  0x35 entrar a QPI
//   QPI (4 bits por ciclo):        0xEB lectura rápida (6 ciclos de espera),
//                                  0x38 escritura, 0x66, 0x99, 0xF5 salir de QPI
// Comprobaciones (cada violación incrementa "errores" y se informa):
//   - ningún comando antes de T_PU (150 us de encendido)
//   - SCLK en bajo cuando baja CE# (modo SPI 0)
//   - tCPH: CE# en alto al menos T_CPH entre transacciones
//   - tCEM: CE# en bajo como máximo T_CEM
//   - tRST: después de 0x99, CE# en alto al menos T_RST
//   - 0x99 solo justo después de 0x66; comandos completos; nada de SCLK extra
// La memoria simulada tiene 2^MEM_BITS bytes (se usan los bits bajos de la
// dirección).
// =============================================================================
module aps6404l_modelo #(
    parameter ID       = 0,
    parameter MEM_BITS = 16,
    parameter T_PU     = 150000,        // ns
    parameter T_CPH    = 18,            // ns
    parameter T_CEM    = 8000,          // ns
    parameter T_RST    = 50,            // ns
    parameter N_WAIT   = 6,             // ciclos de espera de 0xEB
    parameter T_ACLK   = 2              // ns, retardo de la salida tras SCLK
) (
    input  wire       ce_n,
    input  wire       sclk,
    inout  wire [3:0] sio
);
    localparam F_CMD = 0, F_ADDR = 1, F_WAIT = 2, F_RDATA = 3, F_WDATA = 4,
               F_HECHO = 5, F_IGNORA = 6;

    reg  [7:0]  mem [0:(1<<MEM_BITS)-1];
    reg         qpi;
    reg         rst_en;
    reg  [3:0]  dout;
    reg         doe;
    reg  [7:0]  cmd;
    reg  [23:0] adr;
    reg  [3:0]  nib_alto;
    reg         lectura;
    integer     fase, nbits, nwait, nib;
    integer     errores, n_resets, n_escritos, n_leidos, n_transacciones;
    realtime    t_baja, t_sube, t_reset, max_baja;
    reg         hubo_subida, reset_pend;
    integer     i;

    assign sio = doe ? dout : 4'bzzzz;

    initial begin
        for (i = 0; i < (1<<MEM_BITS); i = i + 1) mem[i] = 8'h00;
        qpi = 1'b0;  rst_en = 1'b0;  doe = 1'b0;  dout = 4'h0;
        fase = F_HECHO;  nbits = 0;  nwait = 0;  nib = 0;  cmd = 8'h00;  adr = 24'h0;
        errores = 0;  n_resets = 0;  n_escritos = 0;  n_leidos = 0;  n_transacciones = 0;
        hubo_subida = 1'b0;  reset_pend = 1'b0;  max_baja = 0;  t_baja = 0;  t_sube = 0;  t_reset = 0;
        lectura = 1'b0;  nib_alto = 4'h0;
    end

    task error;
        input [8*64-1:0] msg;
        begin
            errores = errores + 1;
            $display("ERROR [PSRAM%0d] t=%0t ns: %0s", ID, $realtime, msg);
        end
    endtask

    // ------------------------------------------------------------------ CE#
    always @(negedge ce_n) begin
        if ($realtime < T_PU)                                   error("comando antes del tiempo de encendido");
        if (sclk !== 1'b0)                                      error("SCLK no esta en bajo al bajar CE# (modo 0)");
        if (hubo_subida && ($realtime - t_sube) < T_CPH)        error("tCPH: CE# en alto muy poco tiempo");
        if (reset_pend && ($realtime - t_reset) < T_RST)        error("tRST: CE# bajo antes de terminar el reset");
        reset_pend = 1'b0;
        t_baja = $realtime;
        fase   = F_CMD;  nbits = 0;  cmd = 8'h00;  doe = 1'b0;
        n_transacciones = n_transacciones + 1;
    end

    always @(posedge ce_n) begin
        if (n_transacciones > 0) begin
            if (($realtime - t_baja) > T_CEM)  error("tCEM: CE# en bajo demasiado tiempo");
            if (($realtime - t_baja) > max_baja) max_baja = $realtime - t_baja;
            t_sube = $realtime;  hubo_subida = 1'b1;
            doe = 1'b0;
            if (fase == F_CMD && nbits != 0)  error("comando incompleto");
            if (fase == F_HECHO) begin            // comandos que se ejecutan al subir CE#
                case (cmd)
                    8'h66: rst_en = 1'b1;
                    8'h99: begin
                               if (!rst_en) error("0x99 sin 0x66 inmediatamente antes");
                               else begin
                                   qpi = 1'b0;  n_resets = n_resets + 1;
                                   t_reset = $realtime;  reset_pend = 1'b1;
                               end
                               rst_en = 1'b0;
                           end
                    8'h35: begin qpi = 1'b1; rst_en = 1'b0; end
                    8'hF5: begin qpi = 1'b0; rst_en = 1'b0; end
                    default: ;
                endcase
            end else
                rst_en = 1'b0;
            fase = F_HECHO;
        end
    end

    // ------------------------------------------------------ flanco de subida
    always @(posedge sclk) begin
        if (ce_n == 1'b0) begin
            case (fase)
                F_CMD: begin
                    if (qpi) begin cmd = {cmd[3:0], sio};    nbits = nbits + 4; end
                    else     begin cmd = {cmd[6:0], sio[0]}; nbits = nbits + 1; end
                    if (nbits == 8) begin
                        nbits = 0;
                        case (cmd)
                            8'h66, 8'h99, 8'h35, 8'hF5: fase = F_HECHO;
                            8'hEB, 8'h38: begin
                                if (!qpi) error("0xEB / 0x38 solo se modelan en QPI");
                                lectura = (cmd == 8'hEB);
                                fase = F_ADDR;  adr = 24'h0;
                            end
                            default: begin
                                error("comando no soportado");
                                fase = F_IGNORA;
                            end
                        endcase
                    end
                end
                F_ADDR: begin
                    adr = {adr[19:0], sio};  nbits = nbits + 4;
                    if (nbits == 24) begin
                        nbits = 0;
                        if (lectura) begin fase = F_WAIT;  nwait = 0; end
                        else         begin fase = F_WDATA; nib   = 0; end
                    end
                end
                F_WAIT: begin
                    nwait = nwait + 1;
                    if (nwait == N_WAIT) begin fase = F_RDATA; nib = 0; end
                end
                F_WDATA: begin
                    if (nib == 0) begin nib_alto = sio; nib = 1; end
                    else begin
                        mem[adr[MEM_BITS-1:0]] = {nib_alto, sio};
                        adr = adr + 24'd1;  nib = 0;  n_escritos = n_escritos + 1;
                    end
                end
                F_RDATA: ;                            // la memoria saca el dato en la bajada
                F_HECHO: error("ciclos de SCLK de mas despues de un comando de 8 bits");
                default: ;
            endcase
        end
    end

    // ------------------------------------------------------ flanco de bajada
    always @(negedge sclk) begin
        if (ce_n == 1'b0 && fase == F_RDATA) begin
            if (nib == 0) begin
                dout <= #(T_ACLK) mem[adr[MEM_BITS-1:0]][7:4];
                nib = 1;
            end else begin
                dout <= #(T_ACLK) mem[adr[MEM_BITS-1:0]][3:0];
                adr = adr + 24'd1;  nib = 0;  n_leidos = n_leidos + 1;
            end
            doe <= #(T_ACLK) 1'b1;
        end
    end

endmodule
