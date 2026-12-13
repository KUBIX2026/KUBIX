/* hal_sonido.c: sonido minimo de una sola voz sobre perip_i2s (ver hal_sonido.h).
 *
 * Estado: dos punteros (siguiente muestra y fin). audio_servicio() copia los
 * bytes que quepan en la FIFO; cuando se acaba el arreglo, escribe silencio.
 * Sin mezcla, sin multiplicaciones ni divisiones: barato para femtorv32. */
#include "hal_sonido.h"

static const uint8_t *p   = 0;   /* siguiente muestra a enviar */
static const uint8_t *fin = 0;   /* una despues de la ultima */
static int listo = 0;            /* 1 tras sonido_iniciar() */

int sonido_iniciar(void)
{
    if (listo)
        return 0;
    int result = i2s_config(DIV_SONIDO);
    if (result != 0)
        return result;
    p = fin = 0;
    listo = 1;
    audio_servicio();            /* precarga silencio antes del primer frame */
    i2s_start();                 /* EN = 1 */
    return 0;
}

void sonido_reproducir(const uint8_t *muestras, uint32_t n)
{
    if (!listo || muestras == 0 || n == 0)
        return;
    p   = muestras;              /* reemplaza lo que sonara (una sola voz) */
    fin = muestras + n;
}

void sonido_parar(void)
{
    p = fin = 0;
}

int sonido_sonando(void)
{
    return (p != fin);
}

void audio_servicio(void)
{
    if (!listo)
        return;
    uint32_t nivel = i2s_nivel();
    if (nivel >= SONIDO_NIVEL)
        return;
    uint32_t n = SONIDO_NIVEL - nivel;
    do {
        uint8_t m = (p != fin) ? *p++ : 0x80u;   /* muestra o silencio */
        i2s_put(m);
    } while (--n);
}
