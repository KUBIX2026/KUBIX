#!/usr/bin/env python3
"""wav2sonidos.py: lista de WAV -> sonidos.c y sonidos.h para hal_sonido (KUBIX)

    python3 firmware/TOOLS/wav2sonidos.py firmware/PROGRAMS/ASSETS/SONIDOS/sonidos.txt \\
            -o firmware/PROGRAMS/include/i2s/sonidos

(o, desde firmware/PROGRAMS:  make sonidos)

La lista tiene una linea por sonido:

    nombre        archivo                 inicio  fin    pico
    rebote        PONG_8bit_mono.wav      0       0.16   0.85

  nombre   identificador C: queda SONIDO_<nombre>[] y SONIDO_<nombre>_n
  archivo  WAV PCM de 8, 16, 24 o 32 bits, mono o estereo, cualquier
           frecuencia; ruta relativa a la carpeta de la lista
  inicio   segundo donde empieza el recorte ("-" = desde el principio)
  fin      segundo donde termina ("-" = hasta el final)
  pico     pico de salida en [0, 1] tras normalizar ("-" = no normalizar)

Para cada sonido:
  1. Lo pasa a mono en [-1, 1), lo recorta y le pone rampas lineales de 2 ms
     al entrar y 10 ms al salir, para que empiece y termine en 0.
  2. Lo remuestrea a la frecuencia real del I2S, Fs = fclk / (32 * DIV),
     con un nucleo sinc con ventana de Kaiser (beta = 6, 12 cruces por cero
     por lado) y corte en 0.9 veces el Nyquist menor: lo que pase de Fs/2 se
     filtra en vez de doblarse (aliasing). Es el mismo remuestreo de
     tools/mksonidos.py del repo KUBIX2026/I2S.
        27 MHz, DIV = 53  ->  Fs = 15 919.8 Hz  (rango de 16 kHz del MAX98357A)
  3. Normaliza el pico y cuantiza a u8: u = round(128 x) + 128 en [0, 255]
     (128 = silencio). Con 8 bits, la SNR de un seno a escala completa es
     6.02 * 8 + 1.76 = 49.9 dB.
  4. Rellena con 128 hasta un multiplo de 4 muestras: los arreglos quedan
     alineados a 4 bytes y hal_sonido los lee de la flash de a 4 muestras.
"""
import argparse
import math
import os
import shlex
import struct
import sys
import wave

Z = 12            # cruces por cero a cada lado del nucleo
L = 256           # puntos de la tabla por cruce
BETA = 6.0        # Kaiser
ROLLOFF = 0.90    # fc = ROLLOFF * Nyquist menor


def bessel_i0(x):
    s, t, k = 1.0, 1.0, 1
    while t > 1e-12 * s:
        t *= (x / (2 * k)) ** 2
        s += t
        k += 1
    return s


def tabla_nucleo():
    i0b = bessel_i0(BETA)
    tab = []
    for j in range(Z * L + 2):
        u = j / L
        if u >= Z:
            tab.append(0.0)
            continue
        sinc = 1.0 if j == 0 else math.sin(math.pi * u) / (math.pi * u)
        tab.append(sinc * bessel_i0(BETA * math.sqrt(1.0 - (u / Z) ** 2)) / i0b)
    return tab


def leer_wav(ruta):
    """(muestras mono en [-1, 1), frecuencia de muestreo)."""
    try:
        with wave.open(ruta, "rb") as w:
            ch, ancho, fe = w.getnchannels(), w.getsampwidth(), w.getframerate()
            datos = w.readframes(w.getnframes())
    except (OSError, wave.Error, EOFError) as e:
        sys.exit(f"wav2sonidos: {ruta}: no es un WAV PCM legible ({e})")
    n = len(datos) // (ch * ancho)
    if ancho == 1:
        vals = [(b - 128) / 128.0 for b in datos[:n * ch]]
    elif ancho == 2:
        vals = [v / 32768.0 for (v,) in struct.iter_unpack("<h", datos[:n * ch * 2])]
    elif ancho == 3:
        vals = []
        for i in range(0, n * ch * 3, 3):
            v = datos[i] | (datos[i + 1] << 8) | (datos[i + 2] << 16)
            vals.append((v - (1 << 24) if v & 0x800000 else v) / 8388608.0)
    elif ancho == 4:
        vals = [v / 2147483648.0 for (v,) in struct.iter_unpack("<i", datos[:n * ch * 4])]
    else:
        sys.exit(f"wav2sonidos: {ruta}: {8 * ancho} bits por muestra no soportado")
    if ch > 1:
        vals = [sum(vals[i:i + ch]) / ch for i in range(0, n * ch, ch)]
    return vals, fe


def remuestrear(x, fe, fs, tab):
    if not x:
        return []
    rho = ROLLOFF * min(fe, fs) / fe          # = 2 fc / Fe
    paso = fe / fs                            # avance en muestras de entrada
    mitad = Z / rho                           # medio ancho del nucleo [muestras de entrada]
    n_x = len(x)
    y = []
    escala = rho * L
    for m in range(int(math.ceil(n_x * fs / fe))):
        c = m * paso
        n0 = max(0, int(math.ceil(c - mitad)))
        n1 = min(n_x - 1, int(math.floor(c + mitad)))
        acc = 0.0
        for n in range(n0, n1 + 1):
            p = abs(c - n) * escala
            j = int(p)
            if j < Z * L:
                acc += x[n] * (tab[j] + (p - j) * (tab[j + 1] - tab[j]))
        y.append(rho * acc)
    return y


def rampas(x, fe, ms_in=2.0, ms_out=10.0):
    n = len(x)
    a, b = max(1, int(fe * ms_in / 1000)), max(1, int(fe * ms_out / 1000))
    return [v * min(1.0, k / a, (n - 1 - k) / b) for k, v in enumerate(x)]


def leer_lista(ruta):
    sonidos, vistos = [], set()
    base = os.path.dirname(os.path.abspath(ruta))
    with open(ruta, encoding="utf-8") as f:
        for num, linea in enumerate(f, 1):
            linea = linea.split("#", 1)[0].strip()
            if not linea:
                continue
            c = linea.split()
            if len(c) != 5:
                sys.exit(f"wav2sonidos: {ruta}:{num}: se esperan 5 columnas (nombre archivo inicio fin pico)")
            nombre, archivo, ini, fin, pico = c
            if not nombre.isidentifier() or nombre in vistos:
                sys.exit(f"wav2sonidos: {ruta}:{num}: nombre '{nombre}' invalido o repetido")
            vistos.add(nombre)
            num_o_nada = lambda t: None if t == "-" else float(t)
            sonidos.append((nombre, os.path.join(base, archivo), archivo,
                            num_o_nada(ini), num_o_nada(fin), num_o_nada(pico)))
    if not sonidos:
        sys.exit(f"wav2sonidos: {ruta}: la lista esta vacia")
    return sonidos


def convertir(entrada, fs, tab):
    nombre, ruta, archivo, ini, fin, pico = entrada
    x, fe = leer_wav(ruta)
    a = 0 if ini is None else int(round(ini * fe))
    b = len(x) if fin is None else min(len(x), int(round(fin * fe)))
    x = rampas(x[a:b], fe)
    y = remuestrear(x, fe, fs, tab)
    if pico is not None:
        p = max((abs(v) for v in y), default=0.0)
        if p > 0:
            g = pico / p
            y = [v * g for v in y]
    u = bytearray(min(255, max(0, int(math.floor(v * 128.0 + 0.5)) + 128)) for v in y)
    u += bytes([128]) * ((-len(u)) % 4)
    return bytes(u)


def escribir(salida, fclk, div, fs, lista, datos, comando):
    total = sum(len(d) for d in datos)
    cab = (f"/* {{nombre}}: generado por firmware/TOOLS/wav2sonidos.py; no editar a mano.\n"
           f" *   {comando}\n"
           f" * Fs = {fclk} / (32 * {div}) = {fs:.1f} Hz, u8 (128 = silencio), "
           f"{len(datos)} sonidos, {total} bytes en la flash.\n")
    with open(salida + ".h", "w", encoding="utf-8") as h:
        h.write(cab.format(nombre=os.path.basename(salida) + ".h"))
        h.write(" *\n * Uso (despues de sonido_iniciar()):\n"
                " *   SONAR(comer);   // = sonido_reproducir(SONIDO_comer, SONIDO_comer_n)\n */\n"
                "#ifndef SONIDOS_H\n#define SONIDOS_H\n\n#include <stdint.h>\n\n")
        h.write(f"#define SONIDOS_FS_HZ {int(round(fs))}u   /* {fs:.1f} Hz */\n\n")
        for (nombre, _, archivo, *_), d in zip(lista, datos):
            h.write(f"extern const uint8_t  SONIDO_{nombre}[];   "
                    f"/* {1000 * len(d) / fs:6.1f} ms  {archivo} */\n")
            h.write(f"extern const uint32_t SONIDO_{nombre}_n;\n")
        h.write("\n#define SONAR(nombre) sonido_reproducir(SONIDO_##nombre, SONIDO_##nombre##_n)\n"
                "\n#endif\n")
    with open(salida + ".c", "w", encoding="utf-8") as c:
        c.write(cab.format(nombre=os.path.basename(salida) + ".c"))
        c.write(" * Los arreglos van en .rodata (flash) y quedan alineados a 4 bytes. */\n"
                f'#include "{os.path.basename(salida)}.h"\n')
        for (nombre, _, archivo, *_), d in zip(lista, datos):
            c.write(f"\n/* {archivo} */\n")
            c.write(f"const uint8_t SONIDO_{nombre}[{len(d)}] __attribute__((aligned(4))) = {{\n")
            for i in range(0, len(d), 16):
                c.write("    " + ",".join(str(v) for v in d[i:i + 16]) + ",\n")
            c.write("};\n")
            c.write(f"const uint32_t SONIDO_{nombre}_n = {len(d)}u;\n")
    return total


def main():
    ap = argparse.ArgumentParser(description="Lista de WAV -> sonidos.c / sonidos.h para hal_sonido.")
    ap.add_argument("lista", help="archivo con una linea por sonido (ver la ayuda del script)")
    ap.add_argument("-o", "--salida", required=True, help="ruta sin extension: escribe .c y .h")
    ap.add_argument("--fclk", type=int, default=27_000_000, help="reloj del SoC en Hz (27 MHz)")
    ap.add_argument("--div", type=int, default=53, help="DIV del I2S (DIV_SONIDO de hal_sonido.h)")
    a = ap.parse_args()
    if a.div < 4:
        sys.exit("wav2sonidos: DIV debe ser >= 4 (DIV_MIN de perip_i2s)")
    fs = a.fclk / (32 * a.div)
    lista = leer_lista(a.lista)
    tab = tabla_nucleo()
    datos = [convertir(e, fs, tab) for e in lista]
    comando = "python3 " + " ".join(shlex.quote(t) for t in
                                    [os.path.relpath(sys.argv[0])] + sys.argv[1:])
    total = escribir(a.salida, a.fclk, a.div, fs, lista, datos, comando)
    for (nombre, _, archivo, *_), d in zip(lista, datos):
        print(f"  {nombre:14s} {1000 * len(d) / fs:7.1f} ms {len(d):7d} B  {archivo}")
    print(f"wav2sonidos: Fs = {fs:.1f} Hz, {len(datos)} sonidos, {total} B -> {a.salida}.c/.h")


if __name__ == "__main__":
    main()
