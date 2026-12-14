`timescale 1ns/1ps
module system_tb;
  reg clk=0, resetn=0;
  always #18.5185 clk=~clk;
  tri1 ps2_clk, ps2_data, scl, sda;
  reg dev_clk_low=0, dev_data_low=0;
  assign ps2_clk=dev_clk_low ? 1'b0 : 1'bz;
  assign ps2_data=dev_data_low ? 1'b0 : 1'bz;
  `include "tasks.svh"

  wire sk, cs, mosi, miso, tx, display_tx, latch, panel_clk;
  wire nes_latch, nes_clock, sio, sc, bclk, lrclk, audio;
  wire matrix_clk, matrix_data, matrix_cs;
  wire [2:0] rgb;
  reg kb_clk=1, kb_data=1;
  reg [3:0] idx=0;
  always @(posedge nes_latch) idx=0;
  always @(posedge nes_clock) idx=idx+1;
  SOC cores(.clk(clk), .resetn(resetn), .RXD(1'b1), .TXD(tx), .DISPLAY_TXD(display_tx),
    .spi_clk(sk), .spi_cs_n(cs), .spi_mosi(mosi), .spi_miso(miso),
    .nes_latch(nes_latch), .nes_clock(nes_clock), .nes_data(idx!=1),
    .ps2_clk(kb_clk), .ps2_dat(kb_data), .mouse_ps2_clk(ps2_clk), .mouse_ps2_dat(ps2_data),
    .i2c_scl(scl), .i2c_sda(sda), .i2s_bclk(bclk), .i2s_lrclk(lrclk), .i2s_sd(audio),
    .sio_sc(sc), .sio_so(sio), .sio_si(sio),
    .MAX7219_CLK(matrix_clk), .MAX7219_CS(matrix_cs), .MAX7219_DIN(matrix_data),
    .LP_CLK(panel_clk), .LATCH(latch), .RGB0(rgb));
  bench_spi_flash_model firmware(.CLK(sk), .CS_N(cs), .MOSI(mosi), .MISO(miso));

  wire [31:0] addr=cores.mem_addr, wdata=cores.mem_wdata, rdata=cores.mem_rdata;
  wire rd=cores.rd, wr=cores.wr;
  integer stage=0, audio_frames=0, rows=0, i2c_edges=0;
  reg [63:0] frame=0;
  reg matrix_ok=0, audio_ok=0, mouse_ok=0, uart_ok=0, display_ok=0, pixel_ok=0;
  always @(posedge clk) if(resetn && wr && addr==32'h1c00) begin
    stage=wdata;
    $display("CPU stage=%0d time=%0t",stage,$time);
  end
  always @(posedge panel_clk) if(stage>=6 && rgb==7) pixel_ok=1;
  always @(posedge latch) if(stage>=6) rows++;
  always @(posedge scl) if(resetn) i2c_edges++;
  always @(posedge lrclk) audio_frames++;
  always @(posedge bclk) if(audio) audio_ok=1;
  always @(posedge matrix_clk) if(!matrix_cs) frame={frame[62:0],matrix_data};
  always @(posedge matrix_cs) if(frame==64'h6543abcd12345678) matrix_ok=1;

  reg [7:0] uart_byte, display_byte;
  initial begin
    wait(resetn); @(negedge tx); #26041.667;
    for(integer i=0;i<8;i++) begin uart_byte[i]=tx; #17361.111; end
    if(uart_byte!==8'h4b || tx!==1'b1) $fatal(1,"UART %h",uart_byte);
    uart_ok=1;
  end
  initial begin
    wait(resetn); @(negedge display_tx); #13020.833;
    for(integer i=0;i<8;i++) begin display_byte[i]=display_tx; #8680.556; end
    if(display_byte!==8'h53 || display_tx!==1'b1) $fatal(1,"DISPLAY %h",display_byte);
    display_ok=1;
  end
  initial begin
    reg [10:0] key;
    key={1'b1,~^8'h3b,8'h3b,1'b0};
    #2000000;
    for(integer i=0;i<11;i++) begin
      kb_data=key[i]; #20000; kb_clk=0; #40000; kb_clk=1; #20000;
    end
  end
  reg [7:0] cmd;
  localparam [71:0] SETUP=72'hfff3c8f364f350f2f4;
  initial begin
    wait(resetn);
    for(integer i=8;i>=0;i--) begin
      dev_recv(cmd);
      if(cmd!==SETUP[8*i+:8]) $fatal(1,"mouse command %h",cmd);
      #100000; dev_send(8'hfa);
      if(i==8) begin #500000; dev_send(8'haa); dev_send(0); end
      if(i==1) dev_send(3);
    end
    #500000; dev_send(8); dev_send(51); dev_send(0); dev_send(0);
    mouse_ok=1;
  end
  initial begin
    $dumpfile("system.fst"); $dumpvars(0,system_tb);
    #2000; resetn=1;
    wait(stage==10 && mouse_ok); #100000;
    $display("UART=%b DISPLAY=%b I2C=%0d I2S=%0d audio=%b MAX7219=%b HUB75=%0d pixel=%b",uart_ok,display_ok,i2c_edges,audio_frames,audio_ok,matrix_ok,rows,pixel_ok);
    if(!(uart_ok && display_ok && i2c_edges>=9 && audio_frames>1 && audio_ok && matrix_ok && rows>32 && pixel_ok))
      $fatal(1,"external signal check failed");
    $display("PASS SOC: flash CPU BRAM UART DISPLAY I2C I2S MAX7219 HUB75 NES keyboard SIO mouse");
    $finish;
  end
  initial begin #90000000; $fatal(1,"timeout at stage %0d, frame=%h",stage,frame); end
endmodule
