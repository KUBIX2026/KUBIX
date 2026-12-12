// rxtx_flash_boot: envoltorio de ARRANQUE. Interfaz igual que MappedSPIFlash
// de KUBIX (rstrb/word_address/rdata/rbusy), para encajar en SOC.v.
//
// Usa el nucleo de arranque (rxtx_flash_core_boot) con la FSM control_boot:
// cada peticion (rstrb) dispara UNA lectura; cuando el dato esta listo
// (ready, 1 ciclo) rbusy baja y el dato se latchea; la FSM vuelve a IDLE y
// queda lista para el siguiente fetch SIN esperas largas.
//
// Byte order: el dato llega corrido 1 bit a la izquierda (shift >>1) y con
// los bytes al reves (swizzle). Orden correcto: PRIMERO >>1, LUEGO swizzle.

module rxtx_flash_boot (
    input  wire        clk,
    input  wire        rstrb,          // read strobe del bus (pulso)
    input  wire [19:0] word_address,   // direccion de palabra del CPU
    output wire [31:0] rdata,          // dato leido
    output wire        rbusy,          // 1 = ocupado (congela al CPU)
    output wire        CLK,
    output wire        CS_N,
    output wire        MOSI,
    input  wire        MISO
);

    // direccion de byte para el comando 0x03.
    wire [23:0] byte_addr = {2'b00, word_address, 2'b00};

    reg         init = 1'b0;
    wire        ready;
    wire [31:0] info_raw;

    // guarda el dato cuando esta listo, para entregarlo estable al CPU.
    reg         have = 1'b0;
    reg [31:0]  data_lat = 32'b0;

    // dato ya corregido: con la recepcion adelantada 1 tick, el dato llega
    // alineado y SOLO hace falta el swizzle (orden de bytes), sin shift >>1.
    wire [31:0] corrected = {info_raw[7:0], info_raw[15:8],
                             info_raw[23:16], info_raw[31:24]};

    always @(posedge clk) begin
        if (rstrb) begin
            init <= 1'b1;        // el CPU pidio: dispara
            have <= 1'b0;        // empieza lectura nueva
        end else if (init && ready) begin
            init     <= 1'b0;    // dato listo: suelta de inmediato
            have     <= 1'b1;
            data_lat <= corrected;
        end
    end

    // rbusy: ocupado desde el disparo hasta que llega 'ready'.
    assign rbusy = init & ~ready;

    // entrega el dato latcheado (estable mientras el CPU lo usa).
    assign rdata = have ? data_lat : corrected;

    // nucleo de arranque (FSM control_boot).
    rxtx_flash_core_boot nucleo (
        .clk(clk),
        .init(init),
        .dato(byte_addr),
        .info_raw(info_raw),
        .ready(ready),
        .MOSI(MOSI),
        .SCLK(CLK),
        .CS(CS_N),
        .MISO(MISO)
    );

endmodule
