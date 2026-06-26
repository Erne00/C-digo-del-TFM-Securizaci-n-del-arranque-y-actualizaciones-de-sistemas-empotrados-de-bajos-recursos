/* =========================================================================
 * @file    secure_ospi.h
 * @brief   Driver OSPI compacto (Mundo Seguro) para programar los slots
 *          secundarios en la flash externa MX25LM51245G (OCTOSPI1).
 *
 *          Reusa la configuracion OPI-DTR que dejo BL2 (la imagen No Segura
 *          ejecuta en XIP desde esta flash). Para borrar/programar conmuta a
 *          modo indirecto y, al terminar, RESTAURA los registros de lectura
 *          memory-mapped tal cual estaban (red de seguridad para que el XIP
 *          del NS sobreviva). Corre desde flash interna segura, por lo que no
 *          necesita ser RAM-resident; cada operacion se hace con las IRQs
 *          enmascaradas para que el NS no haga XIP durante el modo indirecto.
 *
 *          Direcciones = OFFSET dentro del chip OSPI (0-based). El alias
 *          memory-mapped es OSPI_BASE (0x90000000) + offset.
 * ========================================================================= */
#ifndef SECURE_OSPI_H
#define SECURE_OSPI_H

#include "stm32l5xx_hal.h"
#include <stdint.h>

#define SEC_OSPI_BASE_ADDR     (0x90000000UL)  /* alias memory-mapped         */
#define SEC_OSPI_SECTOR_SIZE   (0x1000UL)      /* subsector 4 KB              */
#define SEC_OSPI_PAGE_SIZE     (256UL)         /* pagina de programacion      */

/* Inicializa el handle OSPI y toma la instantanea de los registros de lectura
 * memory-mapped (debe llamarse mientras el XIP esta activo). Idempotente. */
void SEC_OSPI_Init(void);

/* Borra el subsector de 4 KB que contiene 'offset'. Devuelve 0 si OK. */
int  SEC_OSPI_EraseSector(uint32_t offset);

/* Programa 'len' bytes en 'offset' (parte internamente en limites de pagina).
 * El sector ya debe estar borrado. Devuelve 0 si OK. */
int  SEC_OSPI_Program(uint32_t offset, const uint8_t *data, uint32_t len);

/* Lee 'len' bytes desde 'offset' por el alias memory-mapped (XIP). */
void SEC_OSPI_ReadMM(uint32_t offset, uint8_t *data, uint32_t len);

#endif /* SECURE_OSPI_H */
