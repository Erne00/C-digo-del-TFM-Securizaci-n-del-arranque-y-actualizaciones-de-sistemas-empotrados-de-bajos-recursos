/* =========================================================================
 * @file    secure_ble.h
 * @brief   Modulo BLE (SPBTLE-RF0 / BlueNRG-MS) en el Mundo Seguro.
 *          Portado desde app_ble.c (NS). SPI1 + EXTI6 + pila BlueNRG-MS.
 *
 *          HARDWARE (STM32L562E-DK):
 *            PG2 -> SPI1_SCK     PG5 -> BLE_CS  (GPIO salida)
 *            PG3 -> SPI1_MISO    PG6 -> BLE_INT (EXTI6)
 *            PG4 -> SPI1_MOSI    PG8 -> BLE_RSTN(reset)
 *
 *          TrustZone: SPI1 marcado SEC en GTZC; pines PG2-PG6/PG8 con
 *          SECCFGR seguro; linea EXTI6 e IRQ EXTI6_IRQn en estado seguro.
 *          El LED verde (PG12) del mismo puerto permanece NO seguro.
 * ========================================================================= */
#ifndef SECURE_BLE_H
#define SECURE_BLE_H

#include "stm32l5xx_hal.h"
#include <stdint.h>

/* --- Pines del modulo BLE en la L562E-DK --------------------------------- */
#define BLE_PORT            GPIOG
#define BLE_SCK_PIN         GPIO_PIN_2
#define BLE_MISO_PIN        GPIO_PIN_3
#define BLE_MOSI_PIN        GPIO_PIN_4
#define BLE_CS_PIN          GPIO_PIN_5
#define BLE_IRQ_PIN         GPIO_PIN_6
#define BLE_RST_PIN         GPIO_PIN_8
#define BLE_IRQ_LINE        EXTI6_IRQn

/* Longitud maxima del payload de una notificacion (MTU 23 -> 20 utiles). */
#ifndef BLE_MSG_MAX_LEN
#define BLE_MSG_MAX_LEN     20U
#endif

/* --- API interna del modulo (la usan los veneers NSC) -------------------- */
HAL_StatusTypeDef SEC_BLE_Init(void);
void              SEC_BLE_Process(void);
void              SEC_BLE_SendMessage(const char *msg);
void              SEC_BLE_UpdateLight(uint32_t light_pct);
void              SEC_BLE_UpdatePosition(uint8_t pos_code);
uint8_t           SEC_BLE_IsConnected(void);
void              SEC_BLE_Stop(void);
void              SEC_BLE_Restart(void);

/* --- Cargador de firmware por BLE conducido por veneers --- */
void              SEC_FwUpd_Start(void);
void              SEC_FwUpd_Stop(void);
void              SEC_FwUpd_GetStatus(uint32_t *state, uint32_t *image,
                                      uint32_t *size, uint32_t *received,
                                      uint32_t *err, uint32_t *done_seq);

#endif /* SECURE_BLE_H */
