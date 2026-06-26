/* =========================================================================
 * @file    app_adc.h
 * @brief   Menu (No Seguro) de lectura del fotorresistor.
 *
 *          Tras la migracion TrustZone, la logica del ADC vive en el Mundo
 *          Seguro (Secure/.../secure_adc.c). Este modulo NO seguro solo
 *          mantiene el menu interactivo por UART, que obtiene las lecturas
 *          a traves del veneer SECURE_ADC_Read().
 *
 *          La estructura ADC_ResultTypeDef se define en secure_app_nsc.h.
 * ========================================================================= */
#ifndef APP_ADC_H
#define APP_ADC_H

#include "stm32l5xx_hal.h"
#include "secure_app_nsc.h"   /* ADC_ResultTypeDef + SECURE_ADC_Read */

/* Submenu (opcion 6) de lectura continua del fotorresistor hasta pulsar 'x'. */
void APP_ADC_PhotoresistorMenu(void);

#endif /* APP_ADC_H */
