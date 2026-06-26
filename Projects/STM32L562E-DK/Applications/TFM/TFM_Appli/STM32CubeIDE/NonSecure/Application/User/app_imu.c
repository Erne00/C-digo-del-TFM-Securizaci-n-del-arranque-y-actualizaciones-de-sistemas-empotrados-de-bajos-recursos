/* =========================================================================
 * @file    app_imu.c
 * @brief   Menus (No Seguro) del IMU LSM6DSO.
 *
 *          El IMU (I2C1 + DMA1) vive en el Mundo Seguro. El NS lo conduce por
 *          veneers (bajo TFM_LVL=1 corren privilegiados): lanza la lectura DMA,
 *          sondea el estado y recoge los datos; la calibracion es una llamada
 *          directa al veneer.
 * ========================================================================= */
#include "app_imu.h"
#include "com.h"
#include "secure_app_nsc.h"   /* veneers SECURE_IMU_* + IMU_DataTypeDef       */
#include <stdio.h>

/* -------------------------------------------------------------------------
 * APP_IMU_CalibrateGyroMenu  (opcion 4)
 * Llama directamente al veneer SECURE_IMU_CalibrateGyro (bloqueante en el
 * Seguro, ~1-2 s). La placa debe estar en reposo.
 * ------------------------------------------------------------------------- */
void APP_IMU_CalibrateGyroMenu(void)
{
  printf("\r\n===== Calibracion del giroscopio (Mundo Seguro) =========\r\n\n");
  printf("  Mantenga la placa COMPLETAMENTE QUIETA durante el proceso.\r\n");
  printf("  Llamando al veneer SECURE_IMU_CalibrateGyro...\r\n");

  if (SECURE_IMU_CalibrateGyro() == HAL_OK)
  {
    printf("  Calibracion COMPLETADA.\r\n\r\n");
  }
  else
  {
    printf("  ERROR: la calibracion fallo en el Mundo Seguro.\r\n\r\n");
  }
}

/* -------------------------------------------------------------------------
 * APP_IMU_ReadMenu  (opcion 5)
 * Cada ~500 ms lanza una lectura DMA por veneer, espera a que el Mundo Seguro
 * la complete (sondeando SECURE_IMU_GetState) y muestra accel/gyro. La
 * transferencia DMA la completan las ISRs seguras de I2C1/DMA1. Sale con 'x'.
 * ------------------------------------------------------------------------- */
void APP_IMU_ReadMenu(void)
{
  uint8_t  key = 0U, exit = 0U;
  uint32_t last_read = 0U;

  printf("\r\n===== Lectura LSM6DSO con DMA (Mundo Seguro) =============\r\n\n");
  printf("  Acelerometro en mili-g, Giroscopio en mili-dps\r\n");
  printf("  Lectura por veneers SECURE_IMU_* (Mundo Seguro, LVL=1)\r\n");
  printf("  Volver al menu principal ----------------------------- x\r\n\n");

  while (exit == 0U)
  {
    uint32_t now = HAL_GetTick();
    if ((now - last_read) >= 500U)
    {
      last_read = now;

      /* Lanza una lectura DMA y espera (con timeout) a que termine. */
      if (SECURE_IMU_StartReadDMA() == HAL_OK)
      {
        uint32_t t0 = HAL_GetTick();
        while ((SECURE_IMU_GetState() != IMU_DATA_READY) &&
               ((HAL_GetTick() - t0) < 100U))
        {
          /* espera no bloqueante a que las ISRs seguras completen el DMA */
        }

        if (SECURE_IMU_GetState() == IMU_DATA_READY)
        {
          IMU_DataTypeDef d;
          if (SECURE_IMU_GetData(&d) == HAL_OK)
          {
            printf("ACC  X:%6ld mg   Y:%6ld mg   Z:%6ld mg\r\n",
                   (long)d.acc_x, (long)d.acc_y, (long)d.acc_z);
            printf("GYRO X:%6ld mdps Y:%6ld mdps Z:%6ld mdps\r\n\r\n",
                   (long)d.gyro_x, (long)d.gyro_y, (long)d.gyro_z);
          }
        }
        else
        {
          printf("  (lectura IMU no lista a tiempo)\r\n");
        }
      }
    }

    COM_Flush();
    if (COM_Receive(&key, 1U, 10U) == HAL_OK)
      if (key == 'x') exit = 1U;
  }
}
