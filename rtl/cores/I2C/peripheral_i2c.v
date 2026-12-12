`timescale 1ns / 1ps

module peripheral_i2c (
    input  wire        clk,
    input  wire        rst,
    input  wire        cs,
    input  wire [31:0] addr,
    input  wire [31:0] d_in,
    input  wire [3:0]  wmask,
    input  wire        rd,
    output reg  [31:0] d_out,

    inout  wire        scl,
    inout  wire        sda
);

    wire wr = cs && (|wmask);

    reg        cmd_strobe;
    reg [5:0]  cmd_bits;
    reg [6:0]  slave_addr;
    reg [7:0]  tx_data;
    reg [15:0] prescaler;

    wire [7:0] rx_data;
    wire [3:0] status;

    always @(posedge clk) begin
        if (rst) begin
            cmd_strobe <= 1'b0;
            cmd_bits   <= 6'd0;
            slave_addr <= 7'd0;
            tx_data    <= 8'd0;
            prescaler  <= 16'd62; // ~100 kHz por defecto @ 25 MHz
        end else begin
            cmd_strobe <= 1'b0;
            if (wr) begin
                case (addr[3:2])
                    2'b00: begin // 0x00: I2C_REG_CTRL
                        cmd_strobe <= 1'b1;
                        cmd_bits   <= d_in[5:0];
                        if (d_in[0]) slave_addr <= d_in[14:8];
                    end
                    2'b10: begin // 0x08: I2C_REG_DATA (TX)
                        tx_data <= d_in[7:0];
                    end
                    2'b11: begin // 0x0C: I2C_REG_PRESCALER
                        prescaler <= d_in[15:0];
                    end
                    default: ;
                endcase
            end
        end
    end

    always @(*) begin
        d_out = 32'd0;
        if (cs && rd) begin
            case (addr[3:2])
                2'b00: d_out = {17'd0, slave_addr, 2'd0, cmd_bits};
                2'b01: d_out = {28'd0, status};
                2'b10: d_out = {24'd0, rx_data};
                2'b11: d_out = {16'd0, prescaler};
            endcase
        end
    end

    i2c_master_core u_core (
        .clk       (clk),
        .rst       (rst),
        .cmd_strobe(cmd_strobe),
        .cmd_bits  (cmd_bits),
        .slave_addr(slave_addr),
        .tx_data   (tx_data),
        .prescaler (prescaler),
        .rx_data   (rx_data),
        .status    (status),
        .scl       (scl),
        .sda       (sda)
    );

endmodule
