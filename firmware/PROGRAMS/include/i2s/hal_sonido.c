/* hal_sonido.c: sonido minimo de una sola voz sobre perip_i2s (ver hal_sonido.h).
 *
 * Estado: dos punteros (siguiente muestra y fin). audio_servicio() copia a la
 * FIFO las muestras que quepan hasta SONIDO_NIVEL. Cuando se acaba el arreglo
 * no escribe nada mas: con la FIFO vacia perip_i2s transmite silencio
 * (perip_i2s.v: muestra = empty ? 0 : ...). Sin mezcla, sin multiplicaciones
 * ni divisiones: barato para femtorv32. */
#include "hal_sonido.h"

/* Funciones que corren desde la RAM: el linker las pone en .data_and_fastcode
 * y crt0_spiflash.S las copia desde la flash al arrancar. */
#define SONIDO_EN_RAM __attribute__((section(".fastcode"), noinline))

/* Lectura de 4 muestras de una vez (los arreglos de sonidos.c estan
 * alineados a 4 bytes). may_alias: leer un uint8_t[] como palabras. */
typedef uint32_t __attribute__((may_alias)) palabra_t;

static const uint8_t *p   = 0;   /* siguiente muestra a enviar */
static const uint8_t *fin = 0;   /* una despues de la ultima */
static int listo = 0;            /* 1 tras sonido_iniciar() */
static uint32_t huecos = 0;      /* FIFO vacia a mitad de un sonido */

int sonido_iniciar(void)
{
    if (listo)
        return 0;
    int result = i2s_config(DIV_SONIDO);   /* EN = 0, FIFO vacia, banderas en 0 */
    if (result != 0)
        return result;
    p = fin = 0;
    huecos = 0;
    listo = 1;
    i2s_start();                 /* EN = 1: con la FIFO vacia sale silencio */
    return 0;
}

void sonido_reproducir(const uint8_t *muestras, uint32_t n)
{
    if (!listo || muestras == 0 || n == 0)
        return;
    p   = muestras;              /* reemplaza lo que sonara (una sola voz) */
    fin = muestras + n;
    /* Lo que quedaba del sonido anterior en la FIFO se descarta ya. */
    I2S_CONTROL = I2S_CTRL_EN | I2S_CTRL_FLUSH | I2S_CTRL_CLR_ERR;
    audio_servicio();            /* empieza a sonar sin esperar al bucle */
    /* Si una trama pidio muestra entre el FLUSH y la primera escritura,
     * UNDERFLOW quedo en 1 sin que falte sonido: se borra aqui. */
    I2S_CONTROL = I2S_CTRL_EN | I2S_CTRL_CLR_ERR;
}

void sonido_parar(void)
{
    p = fin = 0;
    if (listo)
        I2S_CONTROL = I2S_CTRL_EN | I2S_CTRL_FLUSH;  /* corta tambien lo que estaba en la FIFO */
}

int sonido_sonando(void)
{
    if (!listo)
        return 0;
    return (p != fin) || !(I2S_STATUS & I2S_ST_EMPTY);
}

uint32_t sonido_huecos(void)
{
    return huecos;
}

void SONIDO_EN_RAM audio_servicio(void)
{
    const uint8_t *q = p;
    if (q == fin)                /* nada que enviar */
        return;

    uint32_t st = I2S_STATUS;
    if (st & I2S_ST_UNDERFLOW) { /* la FIFO se vacio con muestras pendientes */
        huecos++;
        I2S_CONTROL = I2S_CTRL_EN | I2S_CTRL_CLR_ERR;
    }
    uint32_t nivel = st & I2S_ST_LEVEL;
    if (nivel >= SONIDO_NIVEL)
        return;
    uint32_t libre  = SONIDO_NIVEL - nivel;
    uint32_t quedan = (uint32_t)(fin - q);
    if (libre > quedan)
        libre = quedan;

    if (((uint32_t)q & 3u) == 0) {          /* 4 muestras por lectura de la flash */
        while (libre >= 4u) {
            uint32_t w = *(const palabra_t *)q;
            I2S_DATA = w;                   /* DATA toma solo [7:0] */
            I2S_DATA = w >> 8;
            I2S_DATA = w >> 16;
            I2S_DATA = w >> 24;
            q += 4;
            libre -= 4u;
        }
    }
    while (libre--)                         /* resto (o arreglo no alineado) */
        I2S_DATA = *q++;
    p = q;
}
