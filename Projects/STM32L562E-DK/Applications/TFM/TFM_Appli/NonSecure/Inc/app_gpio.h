/* =========================================================================
 * @file    app_gpio.h
 * @brief   Interfaz publica del modulo de LED verde (No Seguro).
 *
 *          Tras la migracion TrustZone, el No Seguro SOLO gestiona el LED
 *          verde (PG12). El LED rojo (PD3) y el boton USER (PC13/EXTI13) se
 *          gestionan ahora en el Mundo Seguro (ver Secure/.../secure_button.c).
 * ========================================================================= */
#ifndef APP_GPIO_H
#define APP_GPIO_H

#include "stm32l5xx_hal.h"

/* --- Definiciones de hardware (solo LED verde, NO seguro) ---------------- */
#define PORT_GREEN        GPIOG
#define LED_GREEN         GPIO_PIN_12

/* --- Funciones publicas -------------------------------------------------- */

/* Inicializa el GPIO del LED verde (PG12). Debe llamarse desde main() tras
 * HAL_Init(). El pin PG12 permanece NO seguro (SECCFGR=0). */
void APP_GPIO_Init(void);

/* Submenu de parpadeo del LED verde, no bloqueante, hasta pulsar 'x'. */
void APP_GPIO_BlinkGreenMenu(void);

/* Toggle del LED verde (lo usa el modo monitor). */
void APP_GPIO_ToggleGreen(void);

#endif /* APP_GPIO_H */
