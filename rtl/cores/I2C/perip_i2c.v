`timescale 1ns/1ps
// I1: adaptador al bus FemtoRV32. El decodificador superior genera cs
// para 0x00460000..0x0046ffff. addr es el offset completo de 16 bits.
module perip_i2c (
    input wire clk,
    input wire reset,
    input wire cs,
    input wire [15:0] addr,
    input wire [31:0] d_in,
    input wire rd,
    input wire wr,
    input wire [3:0] wmask,
    output reg [31:0] d_out,
    inout wire scl,
    inout wire sda
);
    wire valid_addr = (addr == 16'h0000) || (addr == 16'h0004) ||
                      (addr == 16'h0008) || (addr == 16'h000c);
    wire valid_read = !reset && cs && rd && valid_addr;
    // Solo accesos de escritura de palabra completa, sin alias.
    wire valid_write = !reset && cs && wr && !rd && (wmask == 4'hf) &&
                       valid_addr && (addr != 16'h0004);
    wire [31:0] core_read;
    peripheral_i2c u_peripheral (
        .clk(clk), .rst(reset), .cs(valid_read || valid_write),
        .addr({16'b0,addr}), .d_in(d_in),
        .wmask(valid_write ? 4'hf : 4'h0), .rd(valid_read),
        .d_out(core_read), .scl(scl), .sda(sda)
    );
    // Retener el dato una vez que termina el pulso rd.
    always @(posedge clk) begin
        if (reset) d_out <= 32'b0;
        else if (cs && rd) d_out <= valid_read ? core_read : 32'b0;
    end
endmodule
