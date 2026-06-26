/* =========================================================================
 * @file    secure_adc.h
 * @brief   Modulo ADC del fotorresistor (PA0 / ADC1_IN5) en el Mundo Seguro.
 *          Portado desde el antiguo app_adc.c (NS) sin printf: los errores
 *          se devuelven como HAL_StatusTypeDef.
 * ========================================================================= */
#ifndef SECURE_ADC_H
#define SECURE_ADC_H

#include "stm32l5xx_hal.h"
#include "secure_app_nsc.h"   /* ADC_ResultTypeDef */

/* Inicializa el ADC1 y PA0 (modo analogico). Llamada desde el init seguro. */
HAL_StatusTypeDef SEC_ADC_Init(void);

/* Lee el fotorresistor promediando varias muestras y rellena *result. */
HAL_StatusTypeDef SEC_ADC_Read(ADC_ResultTypeDef *result);

#endif /* SECURE_ADC_H */
