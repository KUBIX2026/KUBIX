`timescale 1ns/1ps
// =============================================================================
// spiram_mem_TB.v · Prueba de spiram_mem con los modelos de las memorias
//
// Maneja el bus como la FemtoRV32 (femtorv32_quark_un_irq.v):
//  - carga: mem_rstrb un ciclo (EXECUTE); en los ciclos siguientes la CPU
//    mantiene la dirección y, en cada flanco, si mem_rbusy = 0 toma mem_rdata;
//  - almacenamiento: mem_wmask un ciclo (WAIT_ALU_OR_MEM); la CPU revisa
//    mem_wbusy en ese mismo ciclo y sigue esperando mientras valga 1.
// Compara cada lectura con una memoria de referencia byte a byte.
//
// Casos: peticiones durante la inicialización; palabras en las 4 memorias;
// sb y sh en cada carril (lectura-mezcla-escritura); lb/lh no alineados;
// 400 operaciones al azar (lw, sw, sh, sb) sobre 64 palabras; latencias.
// =============================================================================
module spiram_mem_TB;
    reg         clk = 1'b0, reset = 1'b1;
    reg         sel = 1'b0, rstrb = 1'b0;
    reg  [3:0]  wmask = 4'd0;
    reg  [24:0] addr = 25'd0;
    reg  [31:0] wdata = 32'd0;
    wire [31:0] rdata;
    wire        busy, sclk_o, ce_n_o;
    wire [1:0]  sel_o;
    wire [3:0]  sio;
    wire [7:0]  y_n;

    spiram_mem dut (
        .clk(clk), .reset(reset), .sel(sel), .addr(addr), .rstrb(rstrb),
        .wmask(wmask), .wdata(wdata), .rdata(rdata), .busy(busy),
        .sclk_o(sclk_o), .sio_io(sio), .ce_n_o(ce_n_o), .sel_o(sel_o)
    );
    sn74hcs138_modelo dec (.a0(sel_o[0]), .a1(sel_o[1]), .a2(1'b0),
                           .g1(1'b1), .g2a_n(ce_n_o), .g2b_n(1'b0), .y_n(y_n));
    aps6404l_modelo #(.ID(0), .MEM_BITS(18)) m0 (.ce_n(y_n[0]), .sclk(sclk_o), .sio(sio));
    aps6404l_modelo #(.ID(1), .MEM_BITS(18)) m1 (.ce_n(y_n[1]), .sclk(sclk_o), .sio(sio));
    aps6404l_modelo #(.ID(2), .MEM_BITS(18)) m2 (.ce_n(y_n[2]), .sclk(sclk_o), .sio(sio));
    aps6404l_modelo #(.ID(3), .MEM_BITS(18)) m3 (.ce_n(y_n[3]), .sclk(sclk_o), .sio(sio));
    pullup (sio[0]);  pullup (sio[1]);  pullup (sio[2]);  pullup (sio[3]);

    always #18.519 clk = ~clk;          // 27 MHz

    // Memoria de referencia: 4 memorias x 64 KB (índice = {chip, 16 bits}).
    reg [7:0] ref_mem [0:(1<<18)-1];
    function [17:0] ri;                 // índice de referencia de una dirección
        input [24:0] a;
        ri = {a[24:23], a[15:0]};
    endfunction

    integer errores = 0, ciclos, t_max_lw = 0, t_max_sw = 0, t_max_sb = 0;
    reg [31:0] dato;

    // ---- lw: devuelve la palabra alineada y los ciclos de espera ----
    task cpu_lw;
        input  [24:0] a;
        output [31:0] d;
        begin
            @(negedge clk); sel = 1; addr = a; rstrb = 1;     // EXECUTE
            @(negedge clk); rstrb = 0; ciclos = 1;            // WAIT_ALU_OR_MEM
            while (busy) begin @(negedge clk); ciclos = ciclos + 1; end
            d = rdata;                                        // flanco con busy = 0
            @(negedge clk); sel = 0;
        end
    endtask

    // ---- sw/sh/sb: wmask un ciclo, espera mientras busy ----
    task cpu_st;
        input [24:0] a;
        input [31:0] d;                 // ya replicado en los carriles
        input [3:0]  msk;
        integer k;
        begin
            @(negedge clk); sel = 1; addr = a; wdata = d;     // EXECUTE
            @(negedge clk); wmask = msk; ciclos = 1;          // WAIT_ALU_OR_MEM
            #1 if (!busy) begin $display("ERROR: busy = 0 en el ciclo de wmask (%h)", a); errores = errores + 1; end
            @(negedge clk); wmask = 4'd0;
            while (busy) begin @(negedge clk); ciclos = ciclos + 1; end
            sel = 0;
            for (k = 0; k < 4; k = k + 1)
                if (msk[k]) ref_mem[ri({a[24:2], 2'b00}) + k] = d[8*k +: 8];
        end
    endtask

    function [31:0] ref_w;
        input [24:0] a;
        reg [17:0] i;
        begin
            i = ri({a[24:2], 2'b00});
            ref_w = {ref_mem[i+3], ref_mem[i+2], ref_mem[i+1], ref_mem[i]};
        end
    endfunction

    task check;
        input [24:0] a;
        input [8*24-1:0] que;
        begin
            cpu_lw(a, dato);
            if (dato !== ref_w(a)) begin
                $display("ERROR %0s: %h leido %h esperado %h", que, a, dato, ref_w(a));
                errores = errores + 1;
            end
            if (ciclos > t_max_lw) t_max_lw = ciclos;
        end
    endtask

    // sb / sh como los genera la CPU: dato replicado y máscara por carril
    task cpu_sb; input [24:0] a; input [7:0] b;
        cpu_st(a, {4{b}}, 4'b0001 << a[1:0]);
    endtask
    task cpu_sh; input [24:0] a; input [15:0] h;
        cpu_st(a, {2{h}}, a[1] ? 4'b1100 : 4'b0011);
    endtask

    integer i, op, n;
    reg [31:0] lfsr;
    reg [24:0] a;
    function [31:0] sig; input [31:0] x; sig = {x[30:0], x[31] ^ x[21] ^ x[1] ^ x[0]}; endfunction

    initial begin
        $dumpfile("spiram_mem_TB.vcd");
        $dumpvars(1, spiram_mem_TB);
        for (i = 0; i < (1<<18); i = i + 1) ref_mem[i] = 8'hxx;
        repeat (5) @(posedge clk);
        @(negedge clk) reset = 0;

        // 1) Escritura y lectura pedidas en plena inicialización: deben esperar
        //    al fin de la inicialización y hacerse (no perderse).
        cpu_st(25'h0000100, 32'hCAFE_0001, 4'b1111);
        $display("INFO: primera escritura terminada a los %0.1f us (inicializacion incluida)", $realtime/1000.0);
        check(25'h0000100, "durante init");

        // 2) Palabras en las 4 memorias, primera y última palabra de 64 KB
        for (i = 0; i < 4; i = i + 1) begin
            cpu_st({i[1:0], 23'h000000}, 32'h1111_0000 + i, 4'b1111);
            cpu_st({i[1:0], 23'h00FFFC}, 32'h2222_0000 + i, 4'b1111);
            if (ciclos > t_max_sw) t_max_sw = ciclos;
        end
        for (i = 0; i < 4; i = i + 1) begin
            check({i[1:0], 23'h000000}, "chip, inicio");
            check({i[1:0], 23'h00FFFC}, "chip, final");
        end

        // 3) sb en cada carril y sh en las dos mitades, con lb/lh no alineados
        cpu_st(25'h0000200, 32'h4433_2211, 4'b1111);
        cpu_sb(25'h0000200, 8'hA0); if (ciclos > t_max_sb) t_max_sb = ciclos;
        check(25'h0000200, "sb carril 0");
        cpu_sb(25'h0000201, 8'hA1); check(25'h0000201, "sb carril 1");
        cpu_sb(25'h0000202, 8'hA2); check(25'h0000202, "sb carril 2");
        cpu_sb(25'h0000203, 8'hA3); check(25'h0000203, "sb carril 3");
        cpu_sh(25'h0000200, 16'hBEEF); check(25'h0000200, "sh baja");
        cpu_sh(25'h0000202, 16'hF00D); check(25'h0000202, "sh alta");
        if (ref_w(25'h0000200) !== 32'hF00D_BEEF) begin $display("ERROR: referencia mal armada"); errores = errores + 1; end

        // 4) Mezcla al azar sobre 64 palabras (muchas coincidencias de dirección)
        for (i = 0; i < 64; i = i + 1) cpu_st({11'd0, i[5:0], 2'b00} + 25'h0001000, 32'h0, 4'b1111);
        lfsr = 32'h1ACE_B00C;  n = 0;
        for (i = 0; i < 400; i = i + 1) begin
            lfsr = sig(lfsr);
            a  = 25'h0001000 + {17'd0, lfsr[13:8], lfsr[1:0]};
            op = lfsr[17:16];
            case (op)
                0: begin check(a, "azar lw"); n = n + 1; end
                1: cpu_st({a[24:2], 2'b00}, sig(lfsr), 4'b1111);
                2: cpu_sh({a[24:1], 1'b0}, lfsr[31:16]);
                3: cpu_sb(a, lfsr[31:24]);
            endcase
        end
        for (i = 0; i < 64; i = i + 1) check({11'd0, i[5:0], 2'b00} + 25'h0001000, "azar final");

        repeat (50) @(negedge clk);
        n = m0.errores + m1.errores + m2.errores + m3.errores + dec.errores;
        $display("INFO: espera maxima en ciclos de 27 MHz: lw %0d, sw %0d, sb %0d", t_max_lw, t_max_sw, t_max_sb);
        $display("INFO: bytes escritos en las memorias: %0d %0d %0d %0d",
                 m0.n_escritos, m1.n_escritos, m2.n_escritos, m3.n_escritos);
        if (errores == 0 && n == 0)
            $display("PASS: spiram_mem (lw/sw/sh/sb, peticiones en la inicializacion, 4 memorias)");
        else
            $display("FAIL: %0d errores de datos, %0d violaciones en los modelos", errores, n);
        $finish;
    end

    initial begin
        #50_000_000;
        $display("FAIL: tiempo agotado (busy no baja)");
        $finish;
    end
endmodule
