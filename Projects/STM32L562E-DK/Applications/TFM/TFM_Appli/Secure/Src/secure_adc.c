/* =========================================================================
 * @file    secure_adc.c
 * @brief   Implementacion del modulo ADC (fotorresistor) en el Mundo Seguro.
 *
 *          Portado desde NonSecure/.../app_adc.c. Cambios respecto al
 *          original:
 *            - Se ejecuta en el Mundo Seguro (ADC1 marcado SEC en GTZC,
 *              PA0 con SECCFGR seguro en target_cfg.c).
 *            - SIN printf (el UART es no seguro): los errores se devuelven
 *              como HAL_StatusTypeDef y el lado NS los reporta.
 *
 *          Lecciones del desarrollo original que se conservan:
 *            - Reloj sincrono (ADC_CLOCK_SYNC_PCLK_DIV2).
 *            - Regulador interno habilitado antes de HAL_ADC_Init().
 *            - El ADC arranca en Deep Power Down tras reset.
 * ========================================================================= */
#include "secure_adc.h"
#include "stm32l5xx_ll_adc.h"

/* --- Constantes privadas ------------------------------------------------- */
#define VREF_MV                 3300U   /* Tension de referencia en mV       */
#define ADC_MAX_VALUE           4095U   /* Resolucion 12 bits: 2^12 - 1      */
#define ADC_OVERSAMPLING_COUNT  16U     /* Numero de muestras para promediar */

/* --- Variables privadas (en RAM segura por construccion) ----------------- */
static ADC_HandleTypeDef hadc1;

/* -------------------------------------------------------------------------
 * SEC_ADC_Init
 * Configura PA0 como entrada analogica y arranca el ADC1 sobre el canal
 * IN5 (PA0). Saca el ADC de Deep Power Down, habilita el regulador interno,
 * inicializa con reloj sincrono HCLK/2, calibra y configura el canal.
 * @return HAL_OK / HAL_ERROR
 * ------------------------------------------------------------------------- */
HAL_StatusTypeDef SEC_ADC_Init(void)
{
  GPIO_InitTypeDef       GPIO_InitStruct = {0};
  ADC_ChannelConfTypeDef sConfig         = {0};

  /* PA0 en modo analogico puro */
  __HAL_RCC_GPIOA_CLK_ENABLE();
  GPIO_InitStruct.Pin  = GPIO_PIN_0;
  GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /* Reloj del periferico ADC */
  __HAL_RCC_ADC_CLK_ENABLE();

  /* Sacar el ADC de Deep Power Down y estabilizar el regulador interno */
  LL_ADC_DisableDeepPowerDown(ADC1);
  LL_ADC_EnableInternalRegulator(ADC1);
  HAL_Delay(1);     /* >> 20us requeridos por el datasheet */

  hadc1.Instance                   = ADC1;
  hadc1.Init.ClockPrescaler        = ADC_CLOCK_SYNC_PCLK_DIV2;
  hadc1.Init.Resolution            = ADC_RESOLUTION12b;
  hadc1.Init.DataAlign             = ADC_DATAALIGN_RIGHT;
  hadc1.Init.ScanConvMode          = ADC_SCAN_DISABLE;
  hadc1.Init.EOCSelection          = ADC_EOC_SINGLE_CONV;
  hadc1.Init.LowPowerAutoWait      = DISABLE;
  hadc1.Init.ContinuousConvMode    = DISABLE;
  hadc1.Init.NbrOfConversion       = 1;
  hadc1.Init.DiscontinuousConvMode = DISABLE;
  hadc1.Init.ExternalTrigConv      = ADC_SOFTWARE_START;
  hadc1.Init.ExternalTrigConvEdge  = ADC_EXTERNALTRIG_EDGE_NONE;
  hadc1.Init.DMAContinuousRequests = DISABLE;
  hadc1.Init.Overrun               = OVR_DATA_OVERWRITTEN;
  hadc1.Init.OversamplingMode      = DISABLE;

  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    return HAL_ERROR;
  }

  /* Calibracion interna en modo single-ended */
  if (HAL_ADCEx_Calibration_Start(&hadc1, ADC_SINGLE_ENDED) != HAL_OK)
  {
    return HAL_ERROR;
  }

  /* Canal IN5 (PA0) */
  sConfig.Channel      = ADC_CHANNEL_5;
  sConfig.Rank         = ADC_REGULAR_RANK_1;
  sConfig.SamplingTime = ADC_SAMPLETIME_2CYCLE_5;
  sConfig.SingleDiff   = ADC_SINGLE_ENDED;
  sConfig.OffsetNumber = ADC_OFFSET_NONE;
  sConfig.Offset       = 0;

  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    return HAL_ERROR;
  }

  return HAL_OK;
}

/* -------------------------------------------------------------------------
 * SEC_ADC_Read
 * Lee el fotorresistor promediando ADC_OVERSAMPLING_COUNT muestras y rellena
 * result->raw / voltage_mv / light_pct. El llamador (veneer) ya valido el
 * puntero.
 * @return HAL_OK / HAL_ERROR
 * ------------------------------------------------------------------------- */
HAL_StatusTypeDef SEC_ADC_Read(ADC_ResultTypeDef *result)
{
  uint32_t accumulator = 0U;

  if (result == NULL)
  {
    return HAL_ERROR;
  }

  for (uint32_t i = 0U; i < ADC_OVERSAMPLING_COUNT; i++)
  {
    if (HAL_ADC_Start(&hadc1) != HAL_OK)
    {
      return HAL_ERROR;
    }

    if (HAL_ADC_PollForConversion(&hadc1, 10U) != HAL_OK)
    {
      HAL_ADC_Stop(&hadc1);
      return HAL_ERROR;
    }

    accumulator += HAL_ADC_GetValue(&hadc1);
    HAL_ADC_Stop(&hadc1);
  }

  result->raw        = accumulator / ADC_OVERSAMPLING_COUNT;
  result->voltage_mv = (result->raw * VREF_MV) / ADC_MAX_VALUE;
  result->light_pct  = (result->raw * 100U) / ADC_MAX_VALUE;

  return HAL_OK;
}
