`timescale 1ns/1ps

module mouse_tb;
    localparam HALF_PERIOD = 35000;
    reg clk = 0;
    always #500 clk = !clk; // 1 MHz de sistema, temporizaciones PS/2 reales
    reg reset = 1;
    reg cs = 0, rd = 0, wr = 0;
    reg [4:0] addr;
    reg [31:0] d_in;
    wire [31:0] d_out;
    wire irq;
    tri1 ps2_clk, ps2_dat;
    reg device_clk_low = 0, device_data_low = 0;
    assign ps2_clk = device_clk_low ? 1'b0 : 1'bz;
    assign ps2_dat = device_data_low ? 1'b0 : 1'bz;

    peripheral_ps2_mouse_mmio #(.CLK_MHZ(1)) dut (
        .clk(clk), .reset(reset), .cs(cs), .rd(rd), .wr(wr),
        .addr(addr), .d_in(d_in), .wmask(4'b0001), .d_out(d_out),
        .interrupt_request(irq), .data_ps2(ps2_dat), .clk_ps2(ps2_clk)
    );

    task read_reg(input [4:0] address, input [31:0] expected_value);
        begin
            @(negedge clk);
            cs = 1;
            rd = 1;
            addr = address;
            @(negedge clk);
            if (d_out !== expected_value)
                $fatal(1, "MMIO +%h: esperado %h, recibido %h", address, expected_value, d_out);
            cs = 0;
            rd = 0;
        end
    endtask

    task receive_command(input [7:0] expected_command);
        reg [7:0] command;
        reg parity;
        integer i;
        begin
            @(negedge ps2_clk);
            @(posedge ps2_clk);
            if (ps2_dat !== 1'b0)
                $fatal(1, "El host no bajo DATA para solicitar transmision");
            #HALF_PERIOD;
            for (i = 0; i < 10; i = i + 1) begin
                device_clk_low = 1;
                #HALF_PERIOD;
                device_clk_low = 0;
                #(HALF_PERIOD/2);
                if (i < 8)
                    command[i] = ps2_dat;
                else if (i == 8)
                    parity = ps2_dat;
                else if (ps2_dat !== 1'b1)
                    $fatal(1, "Stop invalido en comando %h", command);
                #(HALF_PERIOD/2);
            end
            if (command !== expected_command || parity !== (~^command))
                $fatal(1, "Comando esperado %h, recibido %h, paridad %b", expected_command, command, parity);
            device_data_low = 1;
            #10000;
            device_clk_low = 1;
            #HALF_PERIOD;
            device_clk_low = 0;
            #10000;
            device_data_low = 0;
            #100000;
        end
    endtask

    task send_byte(input [7:0] value, input corrupt_parity);
        reg [10:0] frame;
        integer i;
        begin
            frame = {1'b1, (~^value) ^ corrupt_parity, value, 1'b0};
            for (i = 0; i < 11; i = i + 1) begin
                device_data_low = !frame[i];
                #15000;
                device_clk_low = 1;
                #HALF_PERIOD;
                device_clk_low = 0;
                #25000;
            end
            #75000;
        end
    endtask

    task setup_mouse(input [7:0] mouse_id);
        begin
            receive_command(8'hff);
            send_byte(8'hfa, 0);
            #1000000;
            send_byte(8'haa, 0);
            send_byte(8'h00, 0);
            receive_command(8'hf3);
            send_byte(8'hfa, 0);
            receive_command(8'hc8);
            send_byte(8'hfa, 0);
            receive_command(8'hf3);
            send_byte(8'hfa, 0);
            receive_command(8'h64);
            send_byte(8'hfa, 0);
            receive_command(8'hf3);
            send_byte(8'hfa, 0);
            receive_command(8'h50);
            send_byte(8'hfa, 0);
            receive_command(8'hf2);
            send_byte(8'hfa, 0);
            send_byte(mouse_id, 0);
            receive_command(8'hf4);
            send_byte(8'hfa, 0);
        end
    endtask

    task check_event(input [31:0] packet_count, input [7:0] event_bits);
        begin
            read_reg(5'h18, packet_count);
            read_reg(5'h14, 1);
            if (irq !== 1'b1)
                $fatal(1, "La IRQ debe mantenerse hasta leer DATA");
            read_reg(5'h10, {24'b0, event_bits});
            read_reg(5'h14, 0);
            if (irq !== 1'b0)
                $fatal(1, "Leer DATA debe reconocer la IRQ");
            read_reg(5'h10, {24'b0, event_bits});
        end
    endtask

    initial begin
        #180000000;
        $fatal(1, "La secuencia del mouse no termino");
    end

    initial begin
        repeat (4) @(negedge clk);
        reset = 0;
        @(negedge clk);
        addr = 5'h0c;
        d_in = 1;
        cs = 1;
        wr = 1;
        @(negedge clk);
        cs = 0;
        wr = 0;

        setup_mouse(8'h03);
        send_byte(8'h19, 0); // clic izquierdo, X negativa
        send_byte(8'hc0, 0); // X = -64
        send_byte(8'h40, 0); // Y = 64
        read_reg(5'h18, 0);
        send_byte(8'h0f, 0); // rueda = -1
        check_event(1, 8'h55);

        // Un paquete con paridad invalida reinicia el enlace sin publicar datos.
        send_byte(8'h08, 1);
        read_reg(5'h18, 1);
        read_reg(5'h14, 0);
        setup_mouse(8'h00);

        send_byte(8'h2a, 0); // clic derecho, Y negativa
        send_byte(8'h01, 0); // X = +1
        read_reg(5'h18, 1);
        send_byte(8'hff, 0); // Y = -1
        check_event(2, 8'ha2);

        send_byte(8'h08, 0);
        send_byte(8'h00, 0);
        send_byte(8'h00, 0);
        check_event(3, 8'h00);

        $display("PASS: inicializacion, mouse basico y con rueda, movimiento, clicks, paridad, MMIO e IRQ");
        $finish;
    end
endmodule
