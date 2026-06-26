/* =========================================================================
 * @file    secure_imu.h
 * @brief   Modulo IMU (LSM6DSO por I2C1 + DMA1) en el Mundo Seguro.
 *          Portado desde el antiguo app_imu.c (NS) sin printf.
 * ========================================================================= */
#ifndef SECURE_IMU_H
#define SECURE_IMU_H

#include "stm32l5xx_hal.h"
#include "secure_app_nsc.h"   /* IMU_DataTypeDef, IMU_StateTypeDef */

/* Inicializa I2C1 + DMA1_Ch1 + DMAMUX y verifica el LSM6DSO (WHO_AM_I). */
HAL_StatusTypeDef SEC_IMU_Init(void);

/* Resetea y configura el LSM6DSO (accel 104Hz/+-2g, gyro 104Hz/+-250dps). */
HAL_StatusTypeDef SEC_IMU_Config(void);

/* Lanza la lectura DMA no bloqueante (gyro -> accel). */
HAL_StatusTypeDef SEC_IMU_StartReadDMA(void);

/* Copia los datos del ultimo ciclo DMA a *data (solo si IMU_DATA_READY). */
HAL_StatusTypeDef SEC_IMU_GetData(IMU_DataTypeDef *data);

/* Devuelve el estado de la maquina de estados. */
IMU_StateTypeDef SEC_IMU_GetState(void);

/* Calibra el offset del giroscopio (bloqueante; placa en reposo). */
HAL_StatusTypeDef SEC_IMU_CalibrateGyro(void);

/* Devuelve los offsets de giroscopio (mdps) calculados por la calibracion. */
void SEC_IMU_GetOffsets(int32_t *x, int32_t *y, int32_t *z);

#endif /* SECURE_IMU_H */
