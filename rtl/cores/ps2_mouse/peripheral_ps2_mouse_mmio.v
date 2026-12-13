// Adaptador MMIO para el mouse PS/2. Un desplazamiento de un conteo ya genera una direccion.
module peripheral_ps2_mouse_mmio #(
 parameter CLK_MHZ = 27,
 parameter integer UMBRAL_XY = 0
)(
 input clk, reset, cs, rd, wr,
 input [4:0] addr,
 input [31:0] d_in,
 input [3:0] wmask,
 output [31:0] d_out,
 output done,
 output interrupt_request,
 inout data_ps2, clk_ps2
);
 reg ps2_init;
 reg init_selected;
 reg pending_selected;
 reg [31:0] init_read;
 reg [31:0] pending_read;
 wire [31:0] core_dout;
 reg done_previous;
 reg irq_pending;

 always @(posedge clk) begin
   if(reset) begin
     ps2_init <= 0;
     init_selected <= 0;
     pending_selected <= 0;
     init_read <= 0;
     pending_read <= 0;
     done_previous <= 0;
     irq_pending <= 0;
   end else begin
     done_previous <= done;
     if(done && !done_previous)
       irq_pending <= 1;
     else if(cs && rd && addr==5'h10)
       irq_pending <= 0;

     if(cs && wr && wmask[0] && addr==5'h0c)
       ps2_init <= d_in[0];
     if(cs) begin
       init_selected <= (addr==5'h0c);
       pending_selected <= (addr==5'h14);
       init_read <= {31'b0,ps2_init};
       pending_read <= {31'b0,irq_pending};
     end
   end
 end
 assign d_out = init_selected ? init_read :
                pending_selected ? pending_read : core_dout;
 assign interrupt_request = irq_pending;

 peripheral_ps2_mouse #(.CLK_MHZ(CLK_MHZ), .UMBRAL_XY(UMBRAL_XY)) core (
   .clk(clk),.reset(reset),.ps2_init(ps2_init),
   .d_in(d_in[15:0]),.cs(cs),.addr(addr),.rd(rd),.wr(wr),
   .d_out(core_dout),.done(done),.data_ps2(data_ps2),.clk_ps2(clk_ps2)
 );
endmodule
