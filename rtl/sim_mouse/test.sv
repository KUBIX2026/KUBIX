`timescale 1ns/1ps
module test;
reg clk=0, resetn=0;
always #18.5185 clk=~clk;
tri1 ps2_clk,ps2_data,sda,scl;
reg dev_clk_low=0,dev_data_low=0;
assign ps2_clk=dev_clk_low?1'b0:1'bz;
assign ps2_data=dev_data_low?1'b0:1'bz;
wire sk,cs,mosi,miso,tx;
SOC cores(.clk(clk),.resetn(resetn),.sio_si(1'b1),.RXD(1'b1),.TXD(tx),.ps2_clk(1'b1),.ps2_dat(1'b1),.nes_data(1'b1),.mouse_ps2_clk(ps2_clk),.mouse_ps2_dat(ps2_data),.spi_clk(sk),.spi_cs_n(cs),.spi_mosi(mosi),.spi_miso(miso),.i2c_sda(sda),.i2c_scl(scl));
bench_spi_flash_model firmware(.CLK(sk),.CS_N(cs),.MOSI(mosi),.MISO(miso));
`include "tasks.svh"
wire init=cores.mouse0.ps2_init, irq=cores.mouse_interrupt_request;
wire [31:0] packets=cores.mouse0.core.packet_count;
wire [7:0] buttons=cores.mouse0.core.result;
wire [31:0] peripheral=cores.mouse_dout;
wire selected=cores.cs[7];
wire [31:0] cpu_value=selected?cores.mem_rdata:0;
wire [4:0] offset=selected?cores.mem_addr[4:0]:0;
integer panel=0,reads=0,writes=0,events=0;
reg [31:0] observation=0;
always @(posedge clk) if(cores.cpu_resetn) begin
 if(cores.wr && cores.mem_addr[31:16]==16'h47) panel++;
 if(selected && cores.rd) reads++;
 if(selected && cores.wr && offset==12) writes++;
 if(cores.wr && cores.mem_addr==32'h1c00) begin
  observation<=cores.mem_wdata;
  events<=events+1;
 end
end
reg [7:0] serial;
string line="";
integer lines=0,i;
initial forever begin
 @(negedge tx); #26041.667;
 for(i=0;i<8;i++) begin serial[i]=tx; #17361.111; end
 if(!tx) $fatal(1,"UART stop");
 if(serial==10) begin
  $display("UART %s",line);
  if(lines>=4) $fatal(1,"unexpected UART report");
  if(lines==0 && line!="PS/2 mouse UART") $fatal;
  if(lines==1 && line!="PKT=00000001 OUT=80") $fatal;
  if(lines==2 && line!="PKT=00000002 OUT=80") $fatal;
  if(lines==3 && line!="PKT=00000003 OUT=08") $fatal;
  lines++; line="";
 end else if(serial!=13) line={line,serial};
end
reg [7:0] cmd;
integer k;
reg [7:0] seq[0:8]='{8'hff,8'hf3,8'hc8,8'hf3,8'h64,8'hf3,8'h50,8'hf2,8'hf4};
task automatic packet(input [7:0] st,x,y,z,input [31:0] expected);
 integer n;
 begin
 n=packets+1;
 dev_send(st);dev_send(x);dev_send(y);dev_send(z);
 #100000;
 if(packets!=n) $fatal(1,"count");
 if($test$plusargs("uart")) wait(lines==n+1);
 else begin
  wait(events>=n); @(negedge clk);
  $display("packet=%d OUT=%h game=%h",n,buttons,observation);
  if(observation!==expected) $fatal(1,"expected %h",expected);
 end
 #2000000; if(irq) $fatal(1,"IRQ pending");
 end
endtask
`include "rigor.svh"
initial begin
 $dumpfile("mouse.fst"); $dumpvars(0,test);
 #2000;resetn=1;
 wait(init);
 for(k=0;k<9;k++) begin
  dev_recv(cmd); $display("PS2 %h",cmd);
  if(cmd!==seq[k]) $fatal;
  #100000; dev_send(8'hfa);
  if(k==0) begin #500000;dev_send(8'haa);dev_send(0);end
  if(k==7) dev_send($test$plusargs("basic") ? 0 : 3);
 end
 #500000;
 if($test$plusargs("rigor")) exercise();
 else if($test$plusargs("pong")) begin
 packet(8,0,51,0,26);packet(8,0,51,0,25);packet(40,0,-51,0,26);
 packet(9,0,0,0,32'h21a);
 end else if($test$plusargs("snake")) begin
 packet(8,51,0,0,32'h100e);packet(8,0,51,0,32'h100d);
 packet(8,0,0,1,32'h2100d);
 end else begin
 packet(8,51,0,0,0);packet(8,51,0,0,0);packet(8,0,0,1,0);
 end
 if($test$plusargs("uart") && lines!=4) $fatal(1,"missing UART report");
 if(writes!=($test$plusargs("reset") ? 2 : 1)) $fatal;
 $display("PASS"); $finish;
end
initial begin #350000000; $fatal(1,"timeout init=%b count=%d events=%d",init,packets,events);end
endmodule
