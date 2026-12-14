    task send_bit(input v);
        begin
            dev_data_low = ~v;  #20000;
            dev_clk_low  = 1;   #40000;
            dev_clk_low  = 0;   #20000;           // periodo 80 us
        end
    endtask

    task dev_send(input [7:0] b);
        integer i;
        begin
            // Sin pausa extra entre tramas: prueba rearme rapido de RX.
            send_bit(0);
            for (i = 0; i < 8; i = i + 1) send_bit(b[i]);
            send_bit(~^b);
            send_bit(1);
            dev_data_low = 0;
        end
    endtask

    // ---------- host -> mouse ----------
    task dev_recv(output [7:0] b);
        integer i;
        reg [7:0] r;
        reg       par, stp;
        begin
            r = 0;
            wait (ps2_clk == 0 && dev_clk_low == 0);   // host inhibe la linea
            @(posedge ps2_clk);                        // host libera CLK (DATA=0 -> start)
            #10000;
            for (i = 0; i < 10; i = i + 1) begin       // 8 datos + paridad + stop
                dev_clk_low = 1; #40000;
                if (i < 8)       r[i] = ps2_data;
                else if (i == 8) par  = ps2_data;
                else             stp  = ps2_data;
                dev_clk_low = 0;
                if (i < 9) #40000;
            end
            #20000;                                    // ACK como un mouse real: DATA a 0
            dev_data_low = 1; #20000;                  // ~20 us despues del stop y luego
            dev_clk_low  = 1; #40000;                  // un pulso de reloj
            dev_clk_low  = 0; #10000;
            dev_data_low = 0;
            b = r;
            if (par !== ~^r || stp !== 1'b1) $fatal(1,"Paridad/stop incorrectos");
        end
    endtask
