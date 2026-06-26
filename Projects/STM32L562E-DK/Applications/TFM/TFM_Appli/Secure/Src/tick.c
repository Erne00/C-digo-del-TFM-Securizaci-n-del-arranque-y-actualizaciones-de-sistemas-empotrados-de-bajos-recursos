/**
  ******************************************************************************
  * @file    tick.c
  * @author  MCD Application Team
  * @brief   Tick implementation (Mundo Seguro)
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2019 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
#include "stm32l5xx.h"

/*
 * Base de tiempo del Mundo Seguro. El SysTick seguro no esta en marcha en esta
 * configuracion TF-M, por lo que HAL_GetTick() se implementa sobre TIM2: un
 * timer hardware libre de 32 bits a 1 MHz. HAL_GetTick() devuelve TIM2->CNT/1000
 * (ms), valido tanto en bucles cerrados (HAL_Delay) como en llamadas esporadicas
 * (antirrebote del boton). TIM2 esta en el dominio seguro (GTZC) y su reloj se
 * habilita aqui.
 */

extern uint32_t HAL_RCC_GetPCLK1Freq(void);   /* HAL RCC */

static void sec_tim2_init(void)
{
  uint32_t pclk1;
  uint32_t timclk;
  uint32_t psc;

  /* Reloj de TIM2 (APB1). */
  RCC->APB1ENR1 |= RCC_APB1ENR1_TIM2EN;
  (void)RCC->APB1ENR1;

  /* Frecuencia de entrada del timer: si el prescaler de APB1 != 1, el reloj de
   * los timers es 2 x PCLK1 (regla de STM32). PPRE1 bit2 (>=4) => prescaler!=1. */
  pclk1  = HAL_RCC_GetPCLK1Freq();
  timclk = ((RCC->CFGR & RCC_CFGR_PPRE1_2) != 0U) ? (pclk1 * 2U) : pclk1;

  /* Prescaler para 1 MHz (1 cuenta = 1 us). */
  psc = (timclk / 1000000U);
  if (psc > 0U)
  {
    psc -= 1U;
  }

  TIM2->CR1  = 0U;
  TIM2->PSC  = psc;
  TIM2->ARR  = 0xFFFFFFFFU;          /* TIM2 es de 32 bits */
  TIM2->EGR  = TIM_EGR_UG;           /* carga PSC/ARR */
  TIM2->CR1 |= TIM_CR1_CEN;          /* arranca el contador libre */
}

/**
  * @brief Provide a tick value in millisecond.
  * @retval tick value (ms)
  */
uint32_t HAL_GetTick(void)
{
  static uint8_t initialized = 0U;

  if (!initialized)
  {
    sec_tim2_init();
    initialized = 1U;
  }

  return TIM2->CNT / 1000U;
}
