integer queue_base, queued=0, expected_keys=0;
reg [7:0] last_key;
initial if ($test$plusargs("rigor") && !$value$plusargs("queue=%h",queue_base))
  $fatal(1,"missing queue address");

always @(posedge clk) begin
 if(!cores.cpu_resetn) begin
  queued <= 0;

 end else if($test$plusargs("rigor") && init && cores.wr &&
             cores.mem_addr>=queue_base && cores.mem_addr<queue_base+16) begin
  queued <= queued+1;
  last_key <= cores.mem_wdata[8*cores.mem_addr[1:0] +: 8];
 end
end

integer accepted=0, data_reads=0, panel_before, irq_before, previous_count;
always @(posedge clk) if(!cores.cpu_resetn) data_reads<=0; else begin
 if(cores.CPU.interrupt_accepted) accepted++;
 if(selected && cores.rd && offset==16) data_reads<=data_reads+1;
 if(selected && cores.wr && offset==12 && (!cores.mem_wmask[0] || cores.mem_wdata!=1))
   $fatal(1,"invalid INIT write");
end

task automatic inject(input [7:0] status, dx, dy, wheel, expected_out, expected_key);
 begin
  previous_count=packets;
  dev_send(status); dev_send(dx); dev_send(dy);
  if(!$test$plusargs("basic")) dev_send(wheel);
  #8000000;
  $display("packet=%0d OUT=%h IRQ=%b DATA reads=%0d interrupts=%0d",packets,buttons,irq,data_reads,accepted);
  if(packets!=previous_count+1 || buttons!==expected_out) $fatal(1,"packet mismatch");
  begin
   if(expected_key!=0) expected_keys++;
   $display("queue writes=%0d last key=%0d",queued,last_key);
   if(queued!=expected_keys || (expected_key!=0 && last_key!==expected_key))
    $fatal(1,"wrong or duplicated key");
   if(irq || data_reads!=packets) $fatal(1,"event not acknowledged");
  end
 end
endtask

task automatic exercise;
 begin
  if(packets || irq || writes!=1) $fatal(1,"unexpected startup");
  #50000000;
  if(packets || irq || !panel) $fatal(1,"idle");
  panel_before=panel; irq_before=accepted;
  inject(8,51,0,0,128,3);
  inject(8,51,0,0,128,3);
  inject(8,0,51,0,16,5);
  inject(9,0,0,0,1,1);
  inject(9,0,0,0,1,0);
  inject(8,0,0,0,0,0);
  inject(10,0,0,0,2,2);
  inject(8,0,0,0,0,0);
  if(!$test$plusargs("basic")) inject(8,0,0,1,8,7);
  $display("panel writes during packets=%0d interrupts=%0d",panel-panel_before,accepted-irq_before);
  irq_before=accepted; panel_before=panel;
  #30000000;
  $display("30ms quiet: IRQ=%b interrupts=%0d panel writes=%0d",irq,accepted-irq_before,panel-panel_before);
  if((accepted!=irq_before || irq || queued!=expected_keys))
   $fatal(1,"unexpected activity during idle");
  if(packets!=previous_count+1 || writes!=1) $fatal(1,"spurious packet or INIT");
  if($test$plusargs("reset")) begin
   expected_keys=0; resetn=0; #5000;
   if(init || irq || packets) $fatal(1,"reset");
   resetn=1;
   wait(init);
   for(k=0;k<9;k++) begin
    dev_recv(cmd);
    if(cmd!==seq[k]) $fatal(1,"reinit");
    #100000;dev_send(8'hfa);
    if(k==0) begin #500000;dev_send(8'haa);dev_send(0); end
    if(k==7) dev_send(3);
   end
   #500000;
   inject(8,51,0,0,128,3);
   if(writes!=2) $fatal;
   $display("reset and second startup OK");
  end
  $display("Protocol checks complete. Check IRQ and DATA reads for application result.");
 end
endtask
