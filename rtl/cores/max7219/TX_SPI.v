module TX_SPI (
    input wire CLK, RESET,
    input wire [63:0] DATA_TX,
    input wire START_TX, BIT_TICK,
    output wire SDOUT,
    output reg SCLK, CS, DONE_TX
);
    localparam [2:0] START=3'd0, CHECK=3'd1, SCLK0=3'd2,
                     SHIFT_INC=3'd3, END1=3'd4;
    reg [2:0] STATE, NEXT_STATE;
    reg INIT, SH, INC;
    reg [63:0] SHIFT_REG;
    reg [6:0] BIT_CNT;
    wire Z;

    // Registro de estado
    always @(posedge CLK) begin
        if (RESET) STATE <= START;
        else STATE <= NEXT_STATE;
    end

    // Logica de siguiente estado
    always @* begin
        NEXT_STATE = STATE;
        case (STATE)
            START: if (START_TX) NEXT_STATE = CHECK;
            CHECK: if (Z) NEXT_STATE = END1;
                   else if (BIT_TICK) NEXT_STATE = SCLK0;
            SCLK0: if (BIT_TICK) NEXT_STATE = SHIFT_INC;
            SHIFT_INC: NEXT_STATE = CHECK;
            END1: NEXT_STATE = START;
            default: NEXT_STATE = START;
        endcase
    end

    // Salidas internas Moore (ruta de datos sincronizada con CLK).
    always @* begin
        case (STATE)
            START:     {INIT, SH, INC} = 3'b100;
            SHIFT_INC: {INIT, SH, INC} = 3'b011;
            default:   {INIT, SH, INC} = 3'b000;
        endcase
    end

    // Salidas externas registradas: se actualizan junto con STATE.
    // Se decodifica NEXT_STATE para conservar la tabla Moore original.
    // Orden: SCLK, CS, DONE_TX.
    always @(posedge CLK) begin
        if (RESET) {SCLK, CS, DONE_TX} <= 3'b110;
        else begin
            case (NEXT_STATE)
                START:     {SCLK, CS, DONE_TX} <= 3'b110;
                CHECK:     {SCLK, CS, DONE_TX} <= 3'b100;
                SCLK0:     {SCLK, CS, DONE_TX} <= 3'b000;
                SHIFT_INC: {SCLK, CS, DONE_TX} <= 3'b100;
                END1:      {SCLK, CS, DONE_TX} <= 3'b111;
                default:   {SCLK, CS, DONE_TX} <= 3'b110;
            endcase
        end
    end

    // Datapath: registro de corrimiento
    always @(posedge CLK) begin
        if (RESET) SHIFT_REG <= 64'b0;
        else if (INIT) SHIFT_REG <= DATA_TX;
        else if (SH) SHIFT_REG <= {SHIFT_REG[62:0], 1'b0};
    end
    assign SDOUT = SHIFT_REG[63];

    // Datapath: contador y comparador
    always @(posedge CLK) begin
        if (RESET || INIT) BIT_CNT <= 7'd0;
        else if (INC) BIT_CNT <= BIT_CNT + 7'd1;
    end
    assign Z = (BIT_CNT == 7'd64);
endmodule
