// Secuenciador de palabras de 64 bits para TX_SPI.
// NUM_CMDS >= 1. Para otra secuencia, ajustar NUM_CMDS y COMMANDS.
// La primera palabra ocupa los 64 bits mas altos de COMMANDS.
module SECUENCIADOR #(
    parameter integer NUM_CMDS = 14,
    parameter [64*NUM_CMDS-1:0] COMMANDS = {
        {4{16'h0C00}}, {4{16'h0F00}}, {4{16'h0900}},
        {4{16'h0B07}}, {4{16'h0A04}}, {4{16'h0100}},
        {4{16'h0200}}, {4{16'h0300}}, {4{16'h0400}},
        {4{16'h0500}}, {4{16'h0600}}, {4{16'h0700}},
        {4{16'h0800}}, {4{16'h0C01}}
    }
)(
    input wire CLK, RESET, DONE_TX,
    output reg START_TX,
    output wire [63:0] DATA_TX,
    output reg DONE_SEQ
);
    localparam integer SEL_WIDTH = $clog2(NUM_CMDS+1);
    localparam [SEL_WIDTH-1:0] LIMIT = NUM_CMDS;
    localparam [2:0] INI=3'd0, PULSO=3'd1, ESPERA=3'd2,
                     SEL_INC=3'd3, CHECK=3'd4, FIN=3'd5;
    reg [2:0] STATE, NEXT_STATE;
    reg [SEL_WIDTH-1:0] SEL;
    reg Reset, INC;
    wire Z;

    // Unidad de control: registro de estado.
    always @(posedge CLK)
        if (RESET) STATE <= INI;
        else STATE <= NEXT_STATE;

    // Unidad de control: transiciones originales.
    always @* begin
        NEXT_STATE = STATE;
        case (STATE)
            INI: NEXT_STATE = PULSO;
            PULSO: NEXT_STATE = ESPERA;
            ESPERA: if (DONE_TX) NEXT_STATE = SEL_INC;
            SEL_INC: NEXT_STATE = CHECK;
            CHECK: if (Z) NEXT_STATE = FIN;
                   else NEXT_STATE = PULSO;
            FIN: NEXT_STATE = FIN;
            default: NEXT_STATE = INI;
        endcase
    end

    // Salidas internas Moore.
    always @* begin
        case (STATE)
            INI: {Reset, INC} = 2'b10;
            SEL_INC: {Reset, INC} = 2'b01;
            default: {Reset, INC} = 2'b00;
        endcase
    end

    // Salidas registradas, alineadas con el estado actual.
    always @(posedge CLK) begin
        if (RESET) {START_TX, DONE_SEQ} <= 2'b00;
        else begin
            START_TX <= (NEXT_STATE == PULSO);
            DONE_SEQ <= (NEXT_STATE == FIN);
        end
    end

    // Datapath: contador y comparador.
    always @(posedge CLK)
        if (RESET || Reset) SEL <= 0;
        else if (INC) SEL <= SEL + 1'b1;
    assign Z = (SEL == LIMIT);

    // Tabla constante (ROM logica o multiplexor sintetizable).
    // Cada entrada tiene 64 bits. Fuera de rango se entrega NO-OP.
    wire [63:0] ROM [0:NUM_CMDS-1];
    genvar i;
    generate for (i=0; i<NUM_CMDS; i=i+1) begin: CMD_TABLE
        assign ROM[i] = COMMANDS[64*(NUM_CMDS-i)-1 -: 64];
    end endgenerate
    assign DATA_TX = (SEL < LIMIT) ? ROM[SEL] : 64'b0;
endmodule
