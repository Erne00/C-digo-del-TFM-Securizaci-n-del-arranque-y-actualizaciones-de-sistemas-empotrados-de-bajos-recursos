/* =========================================================================
 * @file    secure_imu.c
 * @brief   Implementacion del modulo IMU (LSM6DSO, I2C1 + DMA) en el Mundo
 *          Seguro. Portado desde NonSecure/.../app_imu.c.
 *
 *          Cambios respecto al original:
 *            - Se ejecuta en el Mundo Seguro: I2C1, DMA1 y DMAMUX1 marcados
 *              SEC en GTZC; pines PB6/PB7 con SECCFGR seguro; IRQs
 *              I2C1_EV/ER y DMA1_Channel1 atendidas en el vector seguro.
 *            - SIN printf: los errores se devuelven como HAL_StatusTypeDef.
 *            - Los buffers DMA viven en RAM segura (este binario), de modo
 *              que el DMA (seguro) escribe en memoria segura.
 *
 *          Arquitectura de la transferencia DMA (sin cambios):
 *            gyro (6 bytes) -> callback -> accel (6 bytes) -> DATA_READY.
 *            Los IRQHandler de I2C1_EV/ER y DMA1_Channel1 estan al final.
 * ========================================================================= */
#include "secure_imu.h"
#include <string.h>

/* --- Definiciones de hardware del LSM6DSO -------------------------------- */
#define LSM6DSO_I2C_ADDR        0xD4U
#define LSM6DSO_WHO_AM_I_REG    0x0FU
#define LSM6DSO_WHO_AM_I_VAL    0x6CU
#define LSM6DSO_CTRL1_XL        0x10U
#define LSM6DSO_CTRL2_G         0x11U
#define LSM6DSO_STATUS_REG      0x1EU
#define LSM6DSO_OUTX_L_G        0x22U
#define LSM6DSO_OUTX_L_A        0x28U

/* --- Constantes privadas ------------------------------------------------- */
#define CALIBRATION_SAMPLES     200U
#define I2C_TIMEOUT_MS          100U

/* --- Variables privadas (RAM segura) ------------------------------------- */
static I2C_HandleTypeDef hi2c1;
static DMA_HandleTypeDef hdma_i2c1_rx;

static volatile IMU_StateTypeDef imu_state = IMU_IDLE;

/* Buffers DMA en RAM segura: el DMA seguro escribe aqui los datos crudos. */
static volatile uint8_t dma_buf_gyro[6];
static volatile uint8_t dma_buf_accel[6];

static int32_t gyro_offset_x   = 0;
static int32_t gyro_offset_y   = 0;
static int32_t gyro_offset_z   = 0;
static uint8_t gyro_calibrated = 0U;

/* --- Auxiliares privados (lectura/escritura bloqueante) ------------------ */
static HAL_StatusTypeDef IMU_WriteReg(uint8_t reg, uint8_t value)
{
  return HAL_I2C_Mem_Write(&hi2c1, LSM6DSO_I2C_ADDR,
                           reg, I2C_MEMADD_SIZE_8BIT,
                           &value, 1, I2C_TIMEOUT_MS);
}

static HAL_StatusTypeDef IMU_ReadReg(uint8_t reg, uint8_t *value)
{
  return HAL_I2C_Mem_Read(&hi2c1, LSM6DSO_I2C_ADDR,
                          reg, I2C_MEMADD_SIZE_8BIT,
                          value, 1, I2C_TIMEOUT_MS);
}

static HAL_StatusTypeDef IMU_ReadBurst(uint8_t reg, uint8_t *buf, uint16_t len)
{
  return HAL_I2C_Mem_Read(&hi2c1, LSM6DSO_I2C_ADDR,
                          reg, I2C_MEMADD_SIZE_8BIT,
                          buf, len, I2C_TIMEOUT_MS);
}

/* Convierte 6 bytes crudos (X,Y,Z LE, 16 bits con signo) a unidades fisicas. */
static void IMU_ConvertRaw(const volatile uint8_t *raw,
                           int32_t *x, int32_t *y, int32_t *z,
                           int32_t sensitivity_num, int32_t sensitivity_den)
{
  int16_t raw_val;

  raw_val = (int16_t)((uint16_t)raw[1] << 8 | raw[0]);
  *x = ((int32_t)raw_val * sensitivity_num) / sensitivity_den;

  raw_val = (int16_t)((uint16_t)raw[3] << 8 | raw[2]);
  *y = ((int32_t)raw_val * sensitivity_num) / sensitivity_den;

  raw_val = (int16_t)((uint16_t)raw[5] << 8 | raw[4]);
  *z = ((int32_t)raw_val * sensitivity_num) / sensitivity_den;
}

/* -------------------------------------------------------------------------
 * SEC_IMU_Init
 * Relojes DMA1/DMAMUX1, canal 1 del DMA1 para I2C1_RX, pines I2C1 (PB6/PB7),
 * inicializacion del I2C1, IRQs de evento/error y del DMA, y verificacion
 * del sensor (WHO_AM_I == 0x6C).
 * ------------------------------------------------------------------------- */
HAL_StatusTypeDef SEC_IMU_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  /* Relojes DMA1 y DMAMUX1 (bit propio en el L562). */
  __HAL_RCC_DMA1_CLK_ENABLE();
  __HAL_RCC_DMAMUX1_CLK_ENABLE();

  hdma_i2c1_rx.Instance                 = DMA1_Channel1;
  hdma_i2c1_rx.Init.Request             = DMA_REQUEST_I2C1_RX;
  hdma_i2c1_rx.Init.Direction           = DMA_PERIPH_TO_MEMORY;
  hdma_i2c1_rx.Init.PeriphInc           = DMA_PINC_DISABLE;
  hdma_i2c1_rx.Init.MemInc              = DMA_MINC_ENABLE;
  hdma_i2c1_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
  hdma_i2c1_rx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;
  hdma_i2c1_rx.Init.Mode                = DMA_NORMAL;
  hdma_i2c1_rx.Init.Priority            = DMA_PRIORITY_HIGH;

  if (HAL_DMA_Init(&hdma_i2c1_rx) != HAL_OK)
  {
    return HAL_ERROR;
  }

  /* CRITICO (TrustZone L5): el canal DMA debe ser SEGURO para poder leer un
   * periferico seguro (I2C1) y escribir en RAM segura (los buffers). Sin estos
   * bits del DMA_CCR (SECM/SSEC/DSEC/PRIV), GTZC bloquea la transferencia en
   * silencio: el I2C arranca (1 IRQ de evento) pero el DMA nunca mueve datos. */
  if (HAL_DMA_ConfigChannelAttributes(&hdma_i2c1_rx,
        DMA_CHANNEL_PRIV | DMA_CHANNEL_SEC |
        DMA_CHANNEL_SRC_SEC | DMA_CHANNEL_DEST_SEC) != HAL_OK)
  {
    return HAL_ERROR;
  }

  /* Respaldo manual del DMAMUX si el HAL no lo configuro. */
  if (DMAMUX1_Channel0->CCR == 0x00000000UL && DMA_REQUEST_I2C1_RX != 0UL)
  {
    DMAMUX1_Channel0->CCR = DMA_REQUEST_I2C1_RX & 0x7FUL;
  }
  else if (DMA_REQUEST_I2C1_RX == 0UL)
  {
    DMAMUX1_Channel0->CCR = 16UL;   /* I2C1_RX = peticion 16 en STM32L562 */
  }

  /* IRQ del DMA1 Canal 1 (atendida en el vector seguro). */
  HAL_NVIC_SetPriority(DMA1_Channel1_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(DMA1_Channel1_IRQn);

  /* Pines I2C1 (PB6/PB7). */
  __HAL_RCC_GPIOB_CLK_ENABLE();
  GPIO_InitStruct.Pin       = GPIO_PIN_6 | GPIO_PIN_7;
  GPIO_InitStruct.Mode      = GPIO_MODE_AF_OD;
  GPIO_InitStruct.Pull      = GPIO_NOPULL;
  GPIO_InitStruct.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
  GPIO_InitStruct.Alternate = GPIO_AF4_I2C1;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /* Periferico I2C1. */
  __HAL_RCC_I2C1_CLK_ENABLE();
  hi2c1.Instance              = I2C1;
  hi2c1.Init.Timing           = 0x00B03FDF;
  hi2c1.Init.OwnAddress1      = 0;
  hi2c1.Init.AddressingMode   = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode  = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2      = 0;
  hi2c1.Init.GeneralCallMode  = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode    = I2C_NOSTRETCH_DISABLE;

  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    return HAL_ERROR;
  }

  /* IRQs del I2C1 (necesarias para la fase de escritura del Mem_Read_DMA). */
  HAL_NVIC_SetPriority(I2C1_EV_IRQn, 6, 0);
  HAL_NVIC_EnableIRQ(I2C1_EV_IRQn);
  HAL_NVIC_SetPriority(I2C1_ER_IRQn, 6, 0);
  HAL_NVIC_EnableIRQ(I2C1_ER_IRQn);

  /* Enlazar el handle DMA al handle I2C. */
  __HAL_LINKDMA(&hi2c1, hdmarx, hdma_i2c1_rx);

  /* Verificar presencia del sensor. */
  uint8_t who_am_i = 0U;
  if (IMU_ReadReg(LSM6DSO_WHO_AM_I_REG, &who_am_i) != HAL_OK)
  {
    return HAL_ERROR;
  }
  if (who_am_i != LSM6DSO_WHO_AM_I_VAL)
  {
    return HAL_ERROR;
  }

  imu_state = IMU_IDLE;
  return HAL_OK;
}

/* -------------------------------------------------------------------------
 * SEC_IMU_Config
 * Reset por software del LSM6DSO y configuracion: accel 104Hz/+-2g,
 * gyro 104Hz/+-250dps. Espera el primer dato valido del giroscopio.
 * ------------------------------------------------------------------------- */
HAL_StatusTypeDef SEC_IMU_Config(void)
{
  uint8_t val;
  uint32_t timeout;
  HAL_StatusTypeDef status;

  /* SW_RESET (bit 0 de CTRL3_C = 0x12). */
  if (IMU_WriteReg(0x12U, 0x01U) != HAL_OK)
  {
    return HAL_ERROR;
  }

  timeout = HAL_GetTick() + 100U;
  do
  {
    HAL_Delay(1);
    status = IMU_ReadReg(0x12U, &val);
    if (status != HAL_OK)
    {
      return HAL_ERROR;
    }
  } while ((val & 0x01U) && (HAL_GetTick() < timeout));

  HAL_Delay(10);

  /* Acelerometro: ODR 104Hz, +-2g -> 0x40. */
  if (IMU_WriteReg(LSM6DSO_CTRL1_XL, 0x40U) != HAL_OK)
  {
    return HAL_ERROR;
  }

  /* Giroscopio: ODR 104Hz, +-250dps -> 0x40. */
  if (IMU_WriteReg(LSM6DSO_CTRL2_G, 0x40U) != HAL_OK)
  {
    return HAL_ERROR;
  }

  /* Esperar primer dato valido del giroscopio (bit GDA del STATUS_REG). */
  timeout = HAL_GetTick() + 500U;
  uint8_t status_reg = 0U;
  do
  {
    HAL_Delay(5);
    IMU_ReadReg(LSM6DSO_STATUS_REG, &status_reg);
  } while (!(status_reg & 0x02U) && (HAL_GetTick() < timeout));

  if (!(status_reg & 0x02U))
  {
    return HAL_ERROR;
  }

  /* Esperar a que el bus se libere antes de retornar. */
  HAL_Delay(10);

  return HAL_OK;
}

/* -------------------------------------------------------------------------
 * SEC_IMU_StartReadDMA
 * Lanza la lectura no bloqueante de los 6 bytes del giroscopio por DMA.
 * ------------------------------------------------------------------------- */
HAL_StatusTypeDef SEC_IMU_StartReadDMA(void)
{
  if (imu_state != IMU_IDLE && imu_state != IMU_DATA_READY)
  {
    return HAL_BUSY;
  }

  uint32_t timeout = HAL_GetTick() + 20U;
  while (hi2c1.State != HAL_I2C_STATE_READY)
  {
    if (HAL_GetTick() > timeout)
    {
      return HAL_BUSY;
    }
  }

  __HAL_LINKDMA(&hi2c1, hdmarx, hdma_i2c1_rx);

  imu_state = IMU_READING_GYRO;

  HAL_StatusTypeDef status = HAL_I2C_Mem_Read_DMA(
      &hi2c1, LSM6DSO_I2C_ADDR, LSM6DSO_OUTX_L_G,
      I2C_MEMADD_SIZE_8BIT, (uint8_t *)dma_buf_gyro, 6U);

  if (status != HAL_OK)
  {
    imu_state = IMU_ERROR;
    return HAL_ERROR;
  }

  return HAL_OK;
}

/* -------------------------------------------------------------------------
 * SEC_IMU_GetData
 * Convierte los datos crudos a unidades fisicas y los devuelve. Aplica la
 * correccion de offset del giroscopio si se calibro. Solo si IMU_DATA_READY;
 * tras leer vuelve a IMU_IDLE. El puntero lo valido el veneer.
 * ------------------------------------------------------------------------- */
HAL_StatusTypeDef SEC_IMU_GetData(IMU_DataTypeDef *data)
{
  if (data == NULL)
  {
    return HAL_ERROR;
  }
  if (imu_state != IMU_DATA_READY)
  {
    return HAL_ERROR;
  }

  /* Gyro: 8.75 mdps/LSB para +-250dps -> 875/100. */
  IMU_ConvertRaw(dma_buf_gyro, &data->gyro_x, &data->gyro_y, &data->gyro_z,
                 875, 100);

  if (gyro_calibrated)
  {
    data->gyro_x -= gyro_offset_x;
    data->gyro_y -= gyro_offset_y;
    data->gyro_z -= gyro_offset_z;
  }

  /* Accel: 0.061 mg/LSB para +-2g -> 61/1000. */
  IMU_ConvertRaw(dma_buf_accel, &data->acc_x, &data->acc_y, &data->acc_z,
                 61, 1000);

  imu_state = IMU_IDLE;
  return HAL_OK;
}

/* -------------------------------------------------------------------------
 * SEC_IMU_GetState
 * ------------------------------------------------------------------------- */
IMU_StateTypeDef SEC_IMU_GetState(void)
{
  return imu_state;
}

/* -------------------------------------------------------------------------
 * SEC_IMU_GetOffsets
 * Devuelve los offsets de giroscopio (mdps) calculados por la calibracion.
 * Si aun no se ha calibrado, devuelven 0.
 * ------------------------------------------------------------------------- */
void SEC_IMU_GetOffsets(int32_t *x, int32_t *y, int32_t *z)
{
  if (x != NULL) { *x = gyro_offset_x; }
  if (y != NULL) { *y = gyro_offset_y; }
  if (z != NULL) { *z = gyro_offset_z; }
}

/* --- Callback de fin de transferencia DMA (contexto IRQ seguro) ---------- */
void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
  if (hi2c->Instance != I2C1)
  {
    return;
  }

  if (imu_state == IMU_READING_GYRO)
  {
    imu_state = IMU_READING_ACCEL;

    __HAL_LINKDMA(hi2c, hdmarx, hdma_i2c1_rx);

    HAL_StatusTypeDef status = HAL_I2C_Mem_Read_DMA(
        hi2c, LSM6DSO_I2C_ADDR, LSM6DSO_OUTX_L_A,
        I2C_MEMADD_SIZE_8BIT, (uint8_t *)dma_buf_accel, 6U);

    if (status != HAL_OK)
    {
      imu_state = IMU_ERROR;
    }
  }
  else if (imu_state == IMU_READING_ACCEL)
  {
    imu_state = IMU_DATA_READY;
  }
}

/* --- Diagnostico (TEMP): contadores de IRQ y error I2C ------------------- */
volatile uint32_t g_dbg_dma_irq    = 0U;
volatile uint32_t g_dbg_i2cev_irq  = 0U;
volatile uint32_t g_dbg_i2cer_irq  = 0U;
volatile uint32_t g_dbg_i2c_errcb  = 0U;
volatile uint32_t g_dbg_i2c_errcode = 0U;

/* --- IRQ Handlers (vector seguro) ---------------------------------------- */
void DMA1_Channel1_IRQHandler(void)
{
  g_dbg_dma_irq++;
  HAL_DMA_IRQHandler(&hdma_i2c1_rx);
}

void I2C1_EV_IRQHandler(void)
{
  g_dbg_i2cev_irq++;
  HAL_I2C_EV_IRQHandler(&hi2c1);
}

void I2C1_ER_IRQHandler(void)
{
  g_dbg_i2cer_irq++;
  HAL_I2C_ER_IRQHandler(&hi2c1);
}

void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c)
{
  if (hi2c->Instance == I2C1)
  {
    g_dbg_i2c_errcb++;
    g_dbg_i2c_errcode = hi2c->ErrorCode;
    imu_state = IMU_ERROR;
  }
}

/* -------------------------------------------------------------------------
 * SEC_IMU_CalibrateGyro
 * Toma CALIBRATION_SAMPLES lecturas en reposo, promedia el error por eje y
 * lo guarda como offset (lectura bloqueante por simplicidad). Sin printf.
 * ------------------------------------------------------------------------- */
HAL_StatusTypeDef SEC_IMU_CalibrateGyro(void)
{
  int32_t  sum_x = 0, sum_y = 0, sum_z = 0;
  uint8_t  raw[6];
  int16_t  raw_val;
  uint32_t samples = 0U;
  uint32_t timeout;
  uint8_t  status_reg;
  HAL_StatusTypeDef status;

  while (samples < CALIBRATION_SAMPLES)
  {
    timeout = HAL_GetTick() + 50U;
    do
    {
      HAL_Delay(1);
      status = IMU_ReadReg(LSM6DSO_STATUS_REG, &status_reg);
      if (status != HAL_OK)
      {
        return HAL_ERROR;
      }
    } while (!(status_reg & 0x02U) && (HAL_GetTick() < timeout));

    if (!(status_reg & 0x02U))
    {
      return HAL_ERROR;
    }

    if (IMU_ReadBurst(LSM6DSO_OUTX_L_G, raw, 6) != HAL_OK)
    {
      return HAL_ERROR;
    }

    raw_val = (int16_t)((uint16_t)raw[1] << 8 | raw[0]);
    sum_x  += (int32_t)raw_val;
    raw_val = (int16_t)((uint16_t)raw[3] << 8 | raw[2]);
    sum_y  += (int32_t)raw_val;
    raw_val = (int16_t)((uint16_t)raw[5] << 8 | raw[4]);
    sum_z  += (int32_t)raw_val;
    samples++;
  }

  gyro_offset_x   = (sum_x / (int32_t)CALIBRATION_SAMPLES * 875) / 100;
  gyro_offset_y   = (sum_y / (int32_t)CALIBRATION_SAMPLES * 875) / 100;
  gyro_offset_z   = (sum_z / (int32_t)CALIBRATION_SAMPLES * 875) / 100;
  gyro_calibrated = 1U;

  return HAL_OK;
}
