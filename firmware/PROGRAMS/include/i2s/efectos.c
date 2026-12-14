/* ============================================================================
 * efectos.c: que suena en cada evento de la consola (Equipo I, audio I2S).
 * ----------------------------------------------------------------------------
 * main.c lo incluye despues de los juegos. Como todo el programa es una sola
 * unidad de compilacion (main.c incluye los .c), aqui se leen los contadores
 * que cada juego ya tiene (puntaje, rebotes, eventos de Tetris) y los juegos
 * no tienen que saber nada del sonido. main.c solo llama a:
 *
 *   efecto_tecla(pantalla, tecla)  en handle_key(): menu (mover, aceptar, volver)
 *   efecto_inicio_juego(juego)     al iniciar una partida
 *   efecto_tras_tick(juego)        despues de cada tick del juego
 *   efecto_pausa()                 al pedir pausa
 *   efecto_fin_juego(juego)        al terminar la partida
 *
 * Una sola voz (hal_sonido): el ultimo efecto pedido reemplaza al anterior.
 * ========================================================================== */
#include "hal_sonido.h"
#include "sonidos.h"

static uint32_t efecto_puntos;   /* puntaje del juego en el tick anterior */
static int      efecto_toques;   /* pong: rally_hits en el tick anterior */

/* Puntaje del juego en curso, con lo que cada juego ya expone. */
static uint32_t efecto_puntaje(int juego)
{
    switch (juego) {
    case SNAKE:          return snake_get_score();
    case PONG:           return (uint32_t)(left_score + right_score);
    case SPACE_INVADERS: return si_get_score();
    default:             return 0;
    }
}

/* Menu: un "tic" al mover, dos notas que suben al aceptar y que bajan al
 * volver. Dentro del juego cada juego decide (efecto_tras_tick). */
static void efecto_tecla(int pantalla, int tecla)
{
    if (pantalla == GAME)
        return;
    if (tecla == BTN_A || tecla == BTN_START)
        SONAR(menu_ok);
    else if (tecla == BTN_B)
        SONAR(menu_atras);
    else
        SONAR(menu_mover);
}

static void efecto_inicio_juego(int juego)
{
    efecto_puntos = efecto_puntaje(juego);   /* el juego ya se inicializo */
    efecto_toques = 0;
    SONAR(inicio);
}

static void efecto_pausa(void)
{
    SONAR(pausa);
}

static void efecto_fin_juego(int juego)
{
    switch (juego) {
    case SNAKE:          SONAR(snake_muere); break;
    case SPACE_INVADERS: SONAR(space_muere); break;
    default:             SONAR(game_over);   break;
    }
}

static void efecto_tras_tick(int juego)
{
    if (juego == TETRIS) {
        /* tetris_actualizar() deja en .eventos lo que paso en el cuadro */
        uint8_t ev = tetris.eventos;
        if (tetris_mode != SINGLE)
            ev |= tetris_p2.eventos;
        if (ev & TETRIS_EVT_TETRIS)
            SONAR(tetris_cuatro);
        else if (ev & TETRIS_EVT_LINEA)
            SONAR(tetris_linea);
        else if (ev & TETRIS_EVT_FIJAR)
            SONAR(tetris_fijar);
        else if (ev & TETRIS_EVT_ROTAR)
            SONAR(tetris_rotar);
        return;
    }

    if (juego == PONG && rally_hits != efecto_toques) {
        if (rally_hits != 0)            /* un punto pone rally_hits en 0 */
            SONAR(rebote);
        efecto_toques = rally_hits;
    }

    uint32_t puntos = efecto_puntaje(juego);
    if (puntos > efecto_puntos) {
        if (juego == SNAKE)
            SONAR(comer);
        else if (juego == PONG)
            SONAR(punto);
        else
            SONAR(explosion);           /* Space Invaders: nave o ovni destruido */
    }
    efecto_puntos = puntos;
}
