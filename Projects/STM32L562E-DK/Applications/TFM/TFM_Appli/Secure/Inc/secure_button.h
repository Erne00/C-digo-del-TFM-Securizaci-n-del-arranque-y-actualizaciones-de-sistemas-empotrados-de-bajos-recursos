/* =========================================================================
 * @file    secure_button.h
 * @brief   Boton USER (PC13 / EXTI13) y LED rojo (PD3) en el Mundo Seguro.
 *
 *          La interrupcion del boton y el control del LED rojo se trasladan
 *          al Mundo Seguro. El LED verde (PG12) permanece en el No Seguro.
 *          Los macros del LED rojo se exponen aqui porque tambien los usa el
 *          modulo BLE (control del LED rojo desde el movil).
 * ========================================================================= */
#ifndef SECURE_BUTTON_H
#define SECURE_BUTTON_H

#include "stm32l5xx_hal.h"

/* --- Hardware ------------------------------------------------------------ */
#define PORT_RED          GPIOD
#define LED_RED           GPIO_PIN_3

#define PORT_USER_BUTTON  GPIOC
#define PIN_BUTTON        GPIO_PIN_13

/* Inicializa el LED rojo (salida) y el boton USER (entrada EXTI13 rising),
 * y habilita la IRQ EXTI13 (atendida en el vector seguro). */
void SEC_BUTTON_Init(void);

#endif /* SECURE_BUTTON_H */
