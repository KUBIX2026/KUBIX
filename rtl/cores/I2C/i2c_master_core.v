`timescale 1ns / 1ps

module i2c_master_core (
    input  wire        clk,          // Reloj del sistema
    input  wire        rst,          // Reset síncrono activo en alto

    // Interfaz de control y registros
    input  wire        cmd_strobe,   // Pulso de 1 ciclo al escribir en CTRL
    input  wire [5:0]  cmd_bits,     // [0]:START, [1]:STOP, [2]:WRITE, [3]:READ, [4]:RW, [5]:SW_RST
    input  wire [6:0]  slave_addr,   // Dirección de 7 bits del esclavo
    input  wire [7:0]  tx_data,      // Byte a transmitir
    input  wire [15:0] prescaler,    // Divisor (62 -> ~100 kHz @ 25 MHz)

    output reg  [7:0]  rx_data,      // Último byte recibido
    output wire [3:0]  status,       // [0]:READY, [1]:BUS_HOLD, [2]:DONE, [3]:ACK_ERR

    // Bus físico I2C (Open-Drain)
    inout  wire        scl,
    inout  wire        sda
);

    // Estados de la FSM
    localparam [3:0]
        ST_IDLE          = 4'd0,
        ST_START         = 4'd1,
        ST_REP_START     = 4'd2,
        ST_SEND_BYTE     = 4'd3,
        ST_CHECK_ACK     = 4'd4,
        ST_HOLD          = 4'd5,
        ST_READ_BYTE     = 4'd6,
        ST_SEND_ACK_NACK = 4'd7,
        ST_STOP          = 4'd8;

    // Sub-fases de cada período de SCL
    localparam [1:0]
        Q0 = 2'b00,  // SCL=0 (primera mitad: cambio seguro de SDA)
        Q1 = 2'b01,  // SCL=0 (segunda mitad: tiempo de setup t_SU;DAT)
        Q2 = 2'b10,  // SCL=1 (primera mitad: muestreo de SDA / ACK / Stretch)
        Q3 = 2'b11;  // SCL=1 (segunda mitad: START / STOP / cierre de bit)

    reg [3:0]  state;
    reg [15:0] presc_cnt;
    reg [1:0]  phase;
    reg [7:0]  shift_reg;
    reg [7:0]  rx_shift;
    reg [2:0]  bit_cnt;
    reg        stop_after_read;

    // Banderas de estado
    reg        ready;
    reg        bus_hold;
    reg        done;
    reg        ack_err;

    // Control Open-Drain (0 = drenar a GND, 1 = alta impedancia Z)
    reg        scl_oe_n;
    reg        sda_oe_n;

    assign scl    = (scl_oe_n == 1'b0) ? 1'b0 : 1'bz;
    assign sda    = (sda_oe_n == 1'b0) ? 1'b0 : 1'bz;
    assign status = {ack_err, done, bus_hold, ready};

    // Sincronizador de doble Flip-Flop para evitar metaestabilidad en entradas asíncronas
    reg scl_ff1, scl_sync;
    reg sda_ff1, sda_sync;

    always @(posedge clk) begin
        if (rst) begin
            scl_ff1  <= 1'b1;
            scl_sync <= 1'b1;
            sda_ff1  <= 1'b1;
            sda_sync <= 1'b1;
        end else begin
            scl_ff1  <= scl;
            scl_sync <= scl_ff1;
            sda_ff1  <= sda;
            sda_sync <= sda_ff1;
        end
    end

    // START repetido y STOP liberan SCL en Q1. Esperar antes de cambiar
    // SDA en Q2, incluso si el esclavo mantiene SCL bajo.
    wire early_release = (state == ST_REP_START) || (state == ST_STOP);
    wire waiting_stretch = (scl_oe_n == 1'b1) && (scl_sync == 1'b0) &&
                           ((early_release && phase == Q1) ||
                            (!early_release && phase == Q2 && state != ST_IDLE && state != ST_HOLD));
    wire tick_4x = (presc_cnt == prescaler) && !waiting_stretch;

    always @(posedge clk) begin
        if (rst || (cmd_strobe && cmd_bits[5])) begin
            state           <= ST_IDLE;
            presc_cnt       <= 16'd0;
            phase           <= Q0;
            shift_reg       <= 8'd0;
            rx_shift        <= 8'd0;
            rx_data         <= 8'd0;
            bit_cnt         <= 3'd0;
            stop_after_read <= 1'b0;
            ready           <= 1'b1;
            bus_hold        <= 1'b0;
            done            <= 1'b0;
            ack_err         <= 1'b0;
            scl_oe_n        <= 1'b1;
            sda_oe_n        <= 1'b1;
        end else begin
            // Contador del prescaler
            if (state == ST_IDLE || state == ST_HOLD) begin
                presc_cnt <= 16'd0;
                phase     <= Q0;
            end else if (!waiting_stretch) begin
                if (presc_cnt >= prescaler) begin
                    presc_cnt <= 16'd0;
                    phase     <= phase + 2'd1;
                end else begin
                    presc_cnt <= presc_cnt + 16'd1;
                end
            end

            // Máquina de estados principal
            case (state)
                ST_IDLE: begin
                    scl_oe_n <= 1'b1;
                    sda_oe_n <= 1'b1;
                    ready    <= 1'b1;
                    bus_hold <= 1'b0;
                    if (cmd_strobe && cmd_bits[0]) begin // START
                        shift_reg <= {slave_addr, cmd_bits[4]};
                        bit_cnt   <= 3'd7;
                        ready     <= 1'b0;
                        done      <= 1'b0;
                        ack_err   <= 1'b0;
                        state     <= ST_START;
                    end
                end

                ST_START: begin
                    case (phase)
                        Q0, Q1: begin scl_oe_n <= 1'b1; sda_oe_n <= 1'b1; end
                        Q2:     begin scl_oe_n <= 1'b1; sda_oe_n <= 1'b0; end // SDA baja con SCL=1 (START)
                        Q3:     begin
                            scl_oe_n <= !tick_4x; // Baja SCL al final de Q3
                            sda_oe_n <= 1'b0;
                            if (tick_4x) state <= ST_SEND_BYTE;
                        end
                    endcase
                end

                ST_REP_START: begin
                    case (phase)
                        Q0: begin scl_oe_n <= 1'b0; sda_oe_n <= 1'b1; end // Suelta SDA con SCL=0
                        Q1: begin scl_oe_n <= 1'b1; sda_oe_n <= 1'b1; end // Sube SCL=1
                        Q2: begin scl_oe_n <= 1'b1; sda_oe_n <= 1'b0; end // SDA baja con SCL=1 (Repeated START)
                        Q3: begin
                            scl_oe_n <= !tick_4x;
                            sda_oe_n <= 1'b0;
                            if (tick_4x) state <= ST_SEND_BYTE;
                        end
                    endcase
                end

                ST_SEND_BYTE: begin
                    sda_oe_n <= shift_reg[7]; // 0 -> fuerza 0; 1 -> libera Z
                    case (phase)
                        Q0, Q1: scl_oe_n <= 1'b0;
                        Q2:     scl_oe_n <= 1'b1; // Pulso alto de SCL
                        Q3: begin
                            scl_oe_n <= !tick_4x;
                            if (tick_4x) begin
                                if (bit_cnt == 3'd0) begin
                                    state <= ST_CHECK_ACK;
                                end else begin
                                    shift_reg <= {shift_reg[6:0], 1'b0};
                                    bit_cnt   <= bit_cnt - 3'd1;
                                end
                            end
                        end
                    endcase
                end

                ST_CHECK_ACK: begin
                    sda_oe_n <= 1'b1; // Libera SDA para que el esclavo responda ACK (0) o NACK (1)
                    case (phase)
                        Q0, Q1: scl_oe_n <= 1'b0;
                        Q2: begin
                            scl_oe_n <= 1'b1;
                            if (tick_4x) ack_err <= sda_sync; // Muestreo en el centro de SCL=1
                        end
                        Q3: begin
                            scl_oe_n <= !tick_4x;
                            if (tick_4x) begin
                                if (ack_err) begin
                                    state <= ST_STOP; // NACK -> aborta limpiamente con STOP
                                end else begin
                                    ready    <= 1'b1;
                                    bus_hold <= 1'b1;
                                    done     <= 1'b1;
                                    state    <= ST_HOLD;
                                end
                            end
                        end
                    endcase
                end

                ST_HOLD: begin
                    scl_oe_n <= 1'b0; // Mantiene SCL=0 reteniendo el bus
                    ready    <= 1'b1;
                    bus_hold <= 1'b1;
                    if (cmd_strobe) begin
                        ready <= 1'b0;
                        done  <= 1'b0;
                        if (cmd_bits[0]) begin // Repeated START
                            shift_reg <= {slave_addr, cmd_bits[4]};
                            bit_cnt   <= 3'd7;
                            ack_err   <= 1'b0;
                            state     <= ST_REP_START;
                        end else if (cmd_bits[2]) begin // WRITE byte
                            shift_reg <= tx_data;
                            bit_cnt   <= 3'd7;
                            ack_err   <= 1'b0;
                            state     <= ST_SEND_BYTE;
                        end else if (cmd_bits[3]) begin // READ byte (opcionalmente + STOP)
                            bit_cnt         <= 3'd7;
                            rx_shift        <= 8'd0;
                            stop_after_read <= cmd_bits[1];
                            state           <= ST_READ_BYTE;
                        end else if (cmd_bits[1]) begin // STOP
                            state <= ST_STOP;
                        end else begin
                            ready <= 1'b1;
                        end
                    end
                end

                ST_READ_BYTE: begin
                    sda_oe_n <= 1'b1; // SDA en alta impedancia mientras el esclavo transmite
                    case (phase)
                        Q0, Q1: scl_oe_n <= 1'b0;
                        Q2: begin
                            scl_oe_n <= 1'b1;
                            if (tick_4x) rx_shift <= {rx_shift[6:0], sda_sync};
                        end
                        Q3: begin
                            scl_oe_n <= !tick_4x;
                            if (tick_4x) begin
                                if (bit_cnt == 3'd0) begin
                                    rx_data <= rx_shift;
                                    state   <= ST_SEND_ACK_NACK;
                                end else begin
                                    bit_cnt <= bit_cnt - 3'd1;
                                end
                            end
                        end
                    endcase
                end

                ST_SEND_ACK_NACK: begin
                    sda_oe_n <= stop_after_read; // 0 = Master ACK (continúa), 1 = Master NACK (termina)
                    case (phase)
                        Q0, Q1: scl_oe_n <= 1'b0;
                        Q2:     scl_oe_n <= 1'b1;
                        Q3: begin
                            scl_oe_n <= !tick_4x;
                            if (tick_4x) begin
                                if (stop_after_read) begin
                                    state <= ST_STOP;
                                end else begin
                                    ready    <= 1'b1;
                                    bus_hold <= 1'b1;
                                    done     <= 1'b1;
                                    state    <= ST_HOLD;
                                end
                            end
                        end
                    endcase
                end

                ST_STOP: begin
                    // SDA sube con SCL alto. Conservar ACK_ERR hasta el proximo START.
                    scl_oe_n <= (phase != Q0);
                    sda_oe_n <= (phase == Q3);
                    if (phase == Q3 && tick_4x) begin
                        bus_hold <= 0;
                        ready <= 1;
                        done <= 1;
                        state <= ST_IDLE;
                    end
                end
                default: state <= ST_IDLE;
            endcase
        end
    end
endmodule
