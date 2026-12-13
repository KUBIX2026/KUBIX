#ifndef KUBIX_I2C_EEPROM_H
#define KUBIX_I2C_EEPROM_H

/*
 * Driver I2C + EEPROM AT24C256 para FemtoRV32 / KUBIX.
 *
 * Archivo unico (header-only): contiene las funciones de bajo nivel I2C
 * y las operaciones de EEPROM. No requiere i2c_eeprom.c, Wishbone ni LiteX.
 *
 * Ubicacion esperada:
 * firmware/PROGRAMS/include/i2_eeprom.h
 *
 * El mapa MMIO se reutiliza desde:
 * firmware/LIBFEMTORV32/HardwareConfig_bits.h
 */

#include <stddef.h>
#include <stdint.h>

#include "../../LIBFEMTORV32/HardwareConfig_bits.h"

/* Direccion I2C de 7 bits. A0, A1 y A2 deben estar en nivel bajo para 0x50. */
#ifndef EEPROM_ADDR
#define EEPROM_ADDR 0x50u
#endif

#if (EEPROM_ADDR < 0x50u) || (EEPROM_ADDR > 0x57u)
#error "EEPROM_ADDR debe estar entre 0x50 y 0x57"
#endif

#define EEPROM_SIZE 0x8000u /* AT24C256: 32 KiB */

/* Codigos de retorno compartidos por todas las funciones. */
typedef enum {
    HW_I2C_OK      =  0,
    HW_I2C_TIMEOUT = -1,
    HW_I2C_NACK    = -2,
    HW_I2C_ARG     = -3,
    HW_I2C_STATE   = -4,
    HW_I2C_MULTIPLE = -5
} hw_i2c_result_t;

/*
 * Inicializa el controlador.
 * clk_hz: frecuencia real del reloj de entrada del periférico, en Hz.
 * Configura SCL nominal a <= 25 kHz, de acuerdo con el driver I9.
 */
static inline int i2c_init(uint32_t clk_hz);

/* Comprueba si la EEPROM responde a su direccion I2C. */
static inline int eeprom_probe(void);

/* Operaciones de un byte. */
static inline int eeprom_write(uint16_t addr, uint8_t dato);
static inline int eeprom_read(uint16_t addr, uint8_t *dato);

/* Operaciones de bloque. */
static inline int eeprom_write_block(uint16_t addr,
                                     const uint8_t *datos,
                                     size_t count);
static inline int eeprom_read_block(uint16_t addr,
                                    uint8_t *datos,
                                    size_t count);


/* ------------------------------------------------------------------------- */
/* Implementacion privada del controlador maestro I2C                        */
/* ------------------------------------------------------------------------- */

/* Bits de CTRL: corresponden a cmd_bits[5:0] de i2c_master_core.v. */
#define KUBIX_I2C_CMD_START   (1u << 0)
#define KUBIX_I2C_CMD_STOP    (1u << 1)
#define KUBIX_I2C_CMD_WRITE   (1u << 2)
#define KUBIX_I2C_CMD_READ    (1u << 3)
#define KUBIX_I2C_CMD_RW      (1u << 4)
#define KUBIX_I2C_CMD_SW_RST  (1u << 5)

#define KUBIX_I2C_ADDR_SHIFT  8u
#define KUBIX_I2C_ADDR_MASK   0x7fu
#define KUBIX_I2C_DATA_MASK   0xffu
#define KUBIX_I2C_PRESC_MASK  0xffffu

/* Bits de STATUS: {ACK_ERR, DONE, BUS_HOLD, READY}. */
#define KUBIX_I2C_STATUS_READY    (1u << 0)
#define KUBIX_I2C_STATUS_BUS_HOLD (1u << 1)
#define KUBIX_I2C_STATUS_DONE     (1u << 2)
#define KUBIX_I2C_STATUS_ACK_ERR  (1u << 3)
#define KUBIX_I2C_STATUS_MASK     0x0fu

/*
 * El RTL avanza cuatro fases por periodo SCL:
 * f_SCL = f_clk / (4 * (prescaler + 1)).
 * I9 configura un maximo nominal de 25 kHz.
 */
#define KUBIX_I2C_QUARTER_HZ          100000u
#define KUBIX_I2C_MIN_QUARTER_CYCLES  4u

/* Limite en iteraciones de sondeo; evita esperas infinitas. */
#define KUBIX_I2C_POLL_LIMIT 100000u

/* 24 sondeos cubren el tiempo de escritura interno de hasta 5 ms. */
#define KUBIX_EEPROM_ACK_ATTEMPTS 24u

#define KUBIX_I2C_STATUS_IDLE_DONE \
    (KUBIX_I2C_STATUS_READY | KUBIX_I2C_STATUS_DONE)

#define KUBIX_I2C_STATUS_HELD_DONE \
    (KUBIX_I2C_STATUS_IDLE_DONE | KUBIX_I2C_STATUS_BUS_HOLD)

/*
 * HardwareConfig_bits.h define las direcciones absolutas:
 * I2C_CTRL, I2C_STATUS, I2C_DATA e I2C_PRESCALER.
 */
#define KUBIX_I2C_REG_CTRL \
    (*(volatile uint32_t *)(uintptr_t)I2C_CTRL)

#define KUBIX_I2C_REG_STATUS \
    (*(volatile uint32_t *)(uintptr_t)I2C_STATUS)

#define KUBIX_I2C_REG_DATA \
    (*(volatile uint32_t *)(uintptr_t)I2C_DATA)

#define KUBIX_I2C_REG_PRESCALER \
    (*(volatile uint32_t *)(uintptr_t)I2C_PRESCALER)

static inline uint32_t kubix_hw_i2c_read_status(void)
{
    return KUBIX_I2C_REG_STATUS & KUBIX_I2C_STATUS_MASK;
}

static inline void kubix_hw_i2c_reset(void)
{
    /*
     * Escribir CTRL[5] genera el pulso de reset por software.
     * No se debe escribir cero inmediatamente despues.
     */
    KUBIX_I2C_REG_CTRL = KUBIX_I2C_CMD_SW_RST;
}

static inline int kubix_hw_i2c_wait_ready(uint32_t *status)
{
    for (uint32_t i = 0; i < KUBIX_I2C_POLL_LIMIT; ++i) {
        *status = kubix_hw_i2c_read_status();
        if ((*status & KUBIX_I2C_STATUS_READY) != 0u)
            return HW_I2C_OK;
    }

    kubix_hw_i2c_reset();
    return HW_I2C_TIMEOUT;
}

static inline int kubix_hw_i2c_command(uint32_t command,
                                       uint32_t expected_status,
                                       int require_bus_hold)
{
    uint32_t status;
    int result = kubix_hw_i2c_wait_ready(&status);

    if (result != HW_I2C_OK)
        return result;

    if (require_bus_hold &&
        ((status & KUBIX_I2C_STATUS_BUS_HOLD) == 0u))
        return HW_I2C_STATE;

    KUBIX_I2C_REG_CTRL = command;

    /* CTRL se registra un ciclo antes de que el maestro acepte la orden.
     * Descartar la primera lectura. Con ejecucion desde SPI un STOP puede
     * terminar antes del primer sondeo y no se llega a observar READY=0. */
    (void)kubix_hw_i2c_read_status();
    for (uint32_t i = 0; i < KUBIX_I2C_POLL_LIMIT; ++i) {
        status = kubix_hw_i2c_read_status();
        if ((status & KUBIX_I2C_STATUS_IDLE_DONE) == KUBIX_I2C_STATUS_IDLE_DONE) {

            /* El RTL genera STOP automaticamente cuando detecta NACK. */
            if ((status & KUBIX_I2C_STATUS_ACK_ERR) != 0u)
                return HW_I2C_NACK;

            if (status == expected_status)
                return HW_I2C_OK;

            kubix_hw_i2c_reset();
            return HW_I2C_STATE;
        }
    }

    kubix_hw_i2c_reset();
    return HW_I2C_TIMEOUT;
}

static inline int kubix_hw_i2c_init(uint32_t clk_hz)
{
    if (clk_hz == 0u)
        return HW_I2C_ARG;

    /*
     * El valor de I9, KUBIX_I2C_QUARTER_HZ=100000, corresponde a
     * 25 kHz de SCL porque el RTL usa cuatro fases por bit.
     */
    uint32_t cycles_per_quarter =
        (clk_hz - 1u) / KUBIX_I2C_QUARTER_HZ + 1u;

    if (cycles_per_quarter < KUBIX_I2C_MIN_QUARTER_CYCLES)
        cycles_per_quarter = KUBIX_I2C_MIN_QUARTER_CYCLES;

    uint32_t prescaler = cycles_per_quarter - 1u;

    if (prescaler > KUBIX_I2C_PRESC_MASK)
        return HW_I2C_ARG;

    kubix_hw_i2c_reset();
    KUBIX_I2C_REG_PRESCALER = prescaler;

    if ((KUBIX_I2C_REG_PRESCALER & KUBIX_I2C_PRESC_MASK) != prescaler)
        return HW_I2C_STATE;

    for (uint32_t i = 0; i < KUBIX_I2C_POLL_LIMIT; ++i) {
        if (kubix_hw_i2c_read_status() == KUBIX_I2C_STATUS_READY)
            return HW_I2C_OK;
    }

    kubix_hw_i2c_reset();
    return HW_I2C_TIMEOUT;
}

static inline int kubix_hw_i2c_start(uint8_t address, uint8_t read_mode)
{
    if ((address > KUBIX_I2C_ADDR_MASK) || (read_mode > 1u))
        return HW_I2C_ARG;

    uint32_t command =
        ((uint32_t)address << KUBIX_I2C_ADDR_SHIFT) |
        KUBIX_I2C_CMD_START |
        ((read_mode != 0u) ? KUBIX_I2C_CMD_RW : 0u);

    return kubix_hw_i2c_command(command,
                                KUBIX_I2C_STATUS_HELD_DONE, 0);
}

static inline int kubix_hw_i2c_write_byte(uint8_t value)
{
    uint32_t status;
    int result = kubix_hw_i2c_wait_ready(&status);

    if (result != HW_I2C_OK)
        return result;

    if ((status & KUBIX_I2C_STATUS_BUS_HOLD) == 0u)
        return HW_I2C_STATE;

    KUBIX_I2C_REG_DATA = value;

    return kubix_hw_i2c_command(KUBIX_I2C_CMD_WRITE,
                                KUBIX_I2C_STATUS_HELD_DONE, 1);
}

static inline int kubix_hw_i2c_read_byte(uint8_t *value, uint8_t last)
{
    if ((value == NULL) || (last > 1u))
        return HW_I2C_ARG;

    uint32_t command = KUBIX_I2C_CMD_READ |
                       ((last != 0u) ? KUBIX_I2C_CMD_STOP : 0u);

    uint32_t expected_status =
        (last != 0u) ? KUBIX_I2C_STATUS_IDLE_DONE
                     : KUBIX_I2C_STATUS_HELD_DONE;

    int result = kubix_hw_i2c_command(command, expected_status, 1);

    if (result == HW_I2C_OK)
        *value = (uint8_t)(KUBIX_I2C_REG_DATA & KUBIX_I2C_DATA_MASK);

    return result;
}

static inline int kubix_hw_i2c_stop(void)
{
    return kubix_hw_i2c_command(KUBIX_I2C_CMD_STOP,
                                KUBIX_I2C_STATUS_IDLE_DONE, 1);
}


/* ------------------------------------------------------------------------- */
/* API publica: memoria EEPROM AT24C256                                      */
/* ------------------------------------------------------------------------- */

static inline int i2c_init(uint32_t clk_hz)
{
    return kubix_hw_i2c_init(clk_hz);
}

static inline int kubix_eeprom_probe_at(uint8_t device)
{
    int result = kubix_hw_i2c_start(device, 0u);

    if (result == HW_I2C_OK)
        result = kubix_hw_i2c_stop();

    return result;
}

static inline int eeprom_probe(void)
{
    return kubix_eeprom_probe_at(EEPROM_ADDR);
}

/* Busca una unica respuesta entre 0x50 y 0x57 tras i2c_init().
 * Solo publica la direccion de 7 bits cuando devuelve HW_I2C_OK. */
static inline int eeprom_detect(uint8_t *device)
{
    if (device == NULL)
        return HW_I2C_ARG;

    uint8_t found = 0;
    for (uint8_t addr = 0x50; addr <= 0x57; ++addr) {
        int rc = kubix_eeprom_probe_at(addr);
        if (rc == HW_I2C_NACK)
            continue;
        if (rc != HW_I2C_OK)
            return rc;
        if (found)
            return HW_I2C_MULTIPLE;
        found = addr;
    }
    if (!found)
        return HW_I2C_NACK;
    *device = found;
    return HW_I2C_OK;
}

static inline int kubix_eeprom_wait_write(uint8_t device)
{
    for (unsigned attempt = 0;
         attempt < KUBIX_EEPROM_ACK_ATTEMPTS;
         ++attempt) {
        int result = kubix_eeprom_probe_at(device);

        if (result != HW_I2C_NACK)
            return result;
    }

    return HW_I2C_TIMEOUT;
}

static inline int kubix_eeprom_set_pointer(uint8_t device, uint16_t addr)
{
    int result = kubix_hw_i2c_start(device, 0u);

    /* AT24C256 recibe primero el byte alto y despues el byte bajo. */
    if (result == HW_I2C_OK)
        result = kubix_hw_i2c_write_byte((uint8_t)(addr >> 8));

    if (result == HW_I2C_OK)
        result = kubix_hw_i2c_write_byte((uint8_t)addr);

    return result;
}

static inline int eeprom_write_at(uint8_t device, uint16_t addr, uint8_t dato)
{
    if (device < 0x50 || device > 0x57 || addr >= EEPROM_SIZE)
        return HW_I2C_ARG;

    int result = kubix_eeprom_set_pointer(device, addr);

    if (result == HW_I2C_OK)
        result = kubix_hw_i2c_write_byte(dato);

    if (result == HW_I2C_OK)
        result = kubix_hw_i2c_stop();

    if (result == HW_I2C_OK)
        result = kubix_eeprom_wait_write(device);

    return result;
}

static inline int eeprom_write(uint16_t addr, uint8_t dato)
{
    return eeprom_write_at(EEPROM_ADDR, addr, dato);
}

static inline int kubix_eeprom_valid_range(uint16_t addr,
                                           const void *datos,
                                           size_t count)
{
    return (addr < EEPROM_SIZE) &&
           (count <= (size_t)(EEPROM_SIZE - addr)) &&
           ((count == 0u) || (datos != NULL));
}

static inline int eeprom_write_block(uint16_t addr,
                                     const uint8_t *datos,
                                     size_t count)
{
    if (!kubix_eeprom_valid_range(addr, datos, count))
        return HW_I2C_ARG;

    /*
     * Mantiene la estrategia de I9: una escritura por byte, con STOP y
     * sondeo ACK. Evita cruzar limites de pagina dentro de una transaccion.
     */
    for (size_t n = 0; n < count; ++n) {
        int result = eeprom_write((uint16_t)(addr + n), datos[n]);

        if (result != HW_I2C_OK)
            return result;
    }

    return HW_I2C_OK;
}

static inline int eeprom_read_at(uint8_t device, uint16_t addr,
                                       uint8_t *datos, size_t count)
{
    if (device < 0x50 || device > 0x57 ||
        !kubix_eeprom_valid_range(addr, datos, count))
        return HW_I2C_ARG;

    if (count == 0u)
        return HW_I2C_OK;

    int result = kubix_eeprom_set_pointer(device, addr);

    /* START repetido: pasa de enviar direccion interna a recibir datos. */
    if (result == HW_I2C_OK)
        result = kubix_hw_i2c_start(device, 1u);

    for (size_t n = 0; (n < count) && (result == HW_I2C_OK); ++n) {
        uint8_t last = (n + 1u == count) ? 1u : 0u;
        result = kubix_hw_i2c_read_byte(&datos[n], last);
    }

    return result;
}

static inline int eeprom_read_block(uint16_t addr, uint8_t *datos, size_t count)
{
    return eeprom_read_at(EEPROM_ADDR, addr, datos, count);
}

static inline int eeprom_read(uint16_t addr, uint8_t *dato)
{
    if (dato == NULL)
        return HW_I2C_ARG;

    return eeprom_read_block(addr, dato, 1u);
}

#endif /* KUBIX_I2C_EEPROM_H */
