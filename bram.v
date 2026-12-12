//%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
//%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
module bram #(
   parameter ADDR_WIDTH = 10,
   parameter WORDS      = (1 << ADDR_WIDTH),
)(
   input                       clk,
   input      [3:0]            wen,
   input      [ADDR_WIDTH-1:0] addr,
   input      [31:0]           wdata,
   output reg [31:0]           rdata
);

   // 32-bit word memory: this lets $readmemh load the firmware image
   // directly (the image is a list of 32-bit words).
   reg [31:0] MEM [0:WORDS-1];

   always @(posedge clk) begin
      if (wen[0]) MEM[addr][ 7:0] <= wdata[ 7:0];
      if (wen[1]) MEM[addr][15:8] <= wdata[15:8];
      if (wen[2]) MEM[addr][23:16] <= wdata[23:16];
      if (wen[3]) MEM[addr][31:24] <= wdata[31:24];

      rdata <= MEM[addr];
   end

endmodule
