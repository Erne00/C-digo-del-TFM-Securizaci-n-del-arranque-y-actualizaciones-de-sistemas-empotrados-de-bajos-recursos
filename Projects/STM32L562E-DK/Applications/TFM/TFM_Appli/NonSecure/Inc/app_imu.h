/* =========================================================================
 * @file    app_imu.h
 * @brief   Menus (No Seguro) del IMU LSM6DSO.
 *
 *          Tras la migracion TrustZone, la logica del IMU (I2C1 + DMA) vive
 *          en el Mundo Seguro (Secure/.../secure_imu.c). Este modulo NO
 *          seguro solo mantiene los menus interactivos por UART, que usan los
 *          veneers SECURE_IMU_* para leer y calibrar.
 *
 *          Las estructuras IMU_DataTypeDef / IMU_StateTypeDef se definen en
 *          secure_app_nsc.h.
 * ========================================================================= */
#ifndef APP_IMU_H
#define APP_IMU_H

#include "stm32l5xx_hal.h"
#include "secure_app_nsc.h"   /* IMU_DataTypeDef, IMU_StateTypeDef, veneers */

/* Submenu (opcion 4): calibra el giroscopio (placa en reposo). */
void APP_IMU_CalibrateGyroMenu(void);

/* Submenu (opcion 5): lectura continua del IMU hasta pulsar 'x'. */
void APP_IMU_ReadMenu(void);

#endif /* APP_IMU_H */
