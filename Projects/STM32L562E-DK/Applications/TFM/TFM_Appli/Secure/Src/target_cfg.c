/*
 * Copyright (c) 2018 Arm Limited
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "cmsis.h"
#include "target_cfg.h"
#include "Driver_MPC.h"
#include "region_defs.h"
#include "tfm_secure_api.h"
#include "tfm_plat_defs.h"
/*  fix me to move to a CMSIS driver */
#include "stm32l5xx_hal.h"
#include <stdio.h>
/* Macros to pick linker symbols */
#define REGION(a, b, c) a##b##c
#define REGION_NAME(a, b, c) REGION(a, b, c)
#define REGION_DECLARE(a, b, c) extern uint32_t REGION_NAME(a, b, c)

/* The section names come from the scatter file */
REGION_DECLARE(Load$$LR$$, LR_NS_PARTITION, $$Base);
REGION_DECLARE(Load$$LR$$, LR_VENEER, $$Base);
REGION_DECLARE(Load$$LR$$, LR_VENEER, $$Limit);
REGION_DECLARE(Load$$LR$$, LR_SECONDARY_PARTITION, $$Base);

const struct memory_region_limits memory_regions =
{
  .non_secure_code_start =
  (uint32_t) &REGION_NAME(Load$$LR$$, LR_NS_PARTITION, $$Base),

  .non_secure_partition_base =
  (uint32_t) &REGION_NAME(Load$$LR$$, LR_NS_PARTITION, $$Base),

  .non_secure_partition_limit =
#if 0
  (uint32_t) &REGION_NAME(Load$$LR$$, LR_NS_PARTITION, $$Base) +
  NS_PARTITION_SIZE - 1,
#else /*  0 */
#if defined(TFM_EXTERNAL_FLASH_ENABLE)
  (uint32_t)(OSPI_FLASH_BASE_ADDRESS + FLASH_AREA_3_OFFSET + FLASH_AREA_3_SIZE - 1),
#else
  (uint32_t)(FLASH_BASE_NS + FLASH_AREA_3_OFFSET + FLASH_AREA_3_SIZE - 1),
#endif /* TFM_EXTERNAL_FLASH_ENABLE */
#endif /* 0 */
  .veneer_base =
  (uint32_t) &REGION_NAME(Load$$LR$$, LR_VENEER, $$Base),

  .veneer_limit =
  (uint32_t) &REGION_NAME(Load$$LR$$, LR_VENEER, $$Limit),
};


/* Define Peripherals NS address range for the platform */
#define PERIPHERALS_BASE_NS_START (PERIPH_BASE_NS)
#define PERIPHERALS_BASE_NS_END   (0x4FFFFFFF)


enum tfm_plat_err_t enable_fault_handlers(void)
{
  NVIC_SetPriority(SecureFault_IRQn, 0);
  /* Enables BUS, MEM, USG and Secure faults */
  SCB->SHCSR |= SCB_SHCSR_USGFAULTENA_Msk
                | SCB_SHCSR_BUSFAULTENA_Msk
                | SCB_SHCSR_MEMFAULTENA_Msk
                | SCB_SHCSR_SECUREFAULTENA_Msk;
  return TFM_PLAT_ERR_SUCCESS;

}

/*----------------- NVIC interrupt target state to NS configuration ----------*/
void nvic_interrupt_target_state_cfg()
{
  /* Target every interrupt to NS; unimplemented interrupts will be WI */
  for (uint8_t i = 0; i < sizeof(NVIC->ITNS) / sizeof(NVIC->ITNS[0]); i++)
  {
    NVIC->ITNS[i] = 0xFFFFFFFF;
  }

  /* Las interrupciones de los perifericos movidos al
   * Mundo Seguro (ADC, I2C/IMU, DMA, boton USER y BLE) deben atenderse en el
   * lado seguro. NVIC_ClearTargetState() pone la IRQ en estado SEGURO (ITNS=0).
   * Esta funcion se ejecuta justo antes del salto a NS (spm_hal.c), por lo que
   * es la ultima palabra sobre el ITNS. */
  NVIC_ClearTargetState(EXTI13_IRQn);        /* boton USER (PC13)      */
  NVIC_ClearTargetState(EXTI6_IRQn);         /* BLE_INT (PG6)          */
  NVIC_ClearTargetState(I2C1_EV_IRQn);       /* IMU I2C1 eventos       */
  NVIC_ClearTargetState(I2C1_ER_IRQn);       /* IMU I2C1 errores       */
  NVIC_ClearTargetState(DMA1_Channel1_IRQn); /* IMU I2C1_RX por DMA    */
  NVIC_ClearTargetState(ADC1_2_IRQn);        /* ADC (por completitud)  */
  NVIC_ClearTargetState(TIM7_IRQn);          /* timer de muestreo seguro */
}
void system_reset_cfg(void)
{
  /*  fix me : not implemented yet */

}

/*----------------- NVIC interrupt enabling for S peripherals ----------------*/
void nvic_interrupt_enable()
{
  /*  interrupt in s not supported at this stage */
}
/*----------------- RCC accessible for non secure --------------- */
/*  allow clock configuration from non secure */
void enable_ns_clk_config(void)
{
  /*  fix me : not implemented yet */

}
/*----------------- GPIO Pin mux configuration for non secure --------------- */
/*  set all pin mux to un-secure */
void pinmux_conf_init_ns(void)
{
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOF_CLK_ENABLE();
  __HAL_RCC_GPIOG_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  GPIOA_S->SECCFGR = 0x0;
  GPIOB_S->SECCFGR = 0x0;
  GPIOC_S->SECCFGR = 0x0;
  GPIOD_S->SECCFGR = 0x0;
  GPIOE_S->SECCFGR = 0x0;
  GPIOF_S->SECCFGR = 0x0;
  GPIOG_S->SECCFGR = 0x0;
  GPIOH_S->SECCFGR = 0x0;
}

/*----------------- GPIO Pin mux: pines que pasan al Mundo Seguro ----------- */
/* Tras dejar todos los pines como no seguros
 * (pinmux_conf_init_ns), marcamos como SEGUROS solo los pines de los
 * perifericos movidos al Mundo Seguro. En GPIOx_S->SECCFGR el bit N controla
 * el pin N (1 = seguro). El LED verde (PG12) y los pines del UART permanecen
 * NO seguros. */
void pinmux_conf_secure(void)
{
  GPIOA_S->SECCFGR |= (1U << 0);                       /* PA0  ADC1_IN5      */
  GPIOB_S->SECCFGR |= (1U << 6) | (1U << 7);           /* PB6/7 I2C1         */
  GPIOC_S->SECCFGR |= (1U << 13);                      /* PC13 boton USER    */
  GPIOD_S->SECCFGR |= (1U << 3);                       /* PD3  LED rojo      */
  GPIOG_S->SECCFGR |= (1U << 2) | (1U << 3) | (1U << 4)
                    | (1U << 5) | (1U << 6) | (1U << 8); /* PG2-6,8 SPI1+BLE */
  /* PG12 (LED verde) se deja NO seguro a proposito. */
}
/*------------------- SAU/IDAU configuration functions -----------------------*/

/* -------------------------------------------------------------------------
 * sau_and_idau_cfg
 * Configura la SAU (Security Attribution Unit) que define que regiones de
 * memoria son no seguras: la particion de codigo no seguro, su RAM, la zona
 * de veneers (llamadas seguras NSC) y el espacio de perifericos. Finalmente
 * habilita y bloquea la SAU. Es codigo de plataforma de TF-M; no se ha
 * modificado para esta aplicacion.
 * ------------------------------------------------------------------------- */
void sau_and_idau_cfg(void)
{
  SCB->NSACR = (SCB->NSACR & ~(SCB_NSACR_CP10_Msk | SCB_NSACR_CP11_Msk)) |
               ((SCB_NSACR_CP10_11_VAL << SCB_NSACR_CP10_Pos) & (SCB_NSACR_CP10_Msk | SCB_NSACR_CP11_Msk));

  FPU->FPCCR = (FPU->FPCCR & ~(FPU_FPCCR_TS_Msk | FPU_FPCCR_CLRONRETS_Msk | FPU_FPCCR_CLRONRET_Msk)) |
               ((FPU_FPCCR_TS_VAL        << FPU_FPCCR_TS_Pos) & FPU_FPCCR_TS_Msk) |
               ((FPU_FPCCR_CLRONRETS_VAL << FPU_FPCCR_CLRONRETS_Pos) & FPU_FPCCR_CLRONRETS_Msk) |
               ((FPU_FPCCR_CLRONRET_VAL  << FPU_FPCCR_CLRONRET_Pos) & FPU_FPCCR_CLRONRET_Msk);

  /* Disable SAU */
  TZ_SAU_Disable();

  /* Configures SAU regions to be non-secure */
  SAU->RNR  = TFM_NS_REGION_CODE;
  SAU->RBAR = (memory_regions.non_secure_partition_base
               & SAU_RBAR_BADDR_Msk);
  SAU->RLAR = (memory_regions.non_secure_partition_limit
               & SAU_RLAR_LADDR_Msk)
              | SAU_RLAR_ENABLE_Msk;

  SAU->RNR  = TFM_NS_REGION_DATA;
  SAU->RBAR = (NS_DATA_START & SAU_RBAR_BADDR_Msk);
  SAU->RLAR = (NS_DATA_LIMIT & SAU_RLAR_LADDR_Msk) | SAU_RLAR_ENABLE_Msk;

  /* Configures veneers region to be non-secure callable */
  SAU->RNR  = TFM_NS_REGION_VENEER;
  SAU->RBAR = (memory_regions.veneer_base  & SAU_RBAR_BADDR_Msk);
  SAU->RLAR = (memory_regions.veneer_limit & SAU_RLAR_LADDR_Msk)
              | SAU_RLAR_ENABLE_Msk
              | SAU_RLAR_NSC_Msk;

  /* Configure the peripherals space */
  SAU->RNR  = TFM_NS_REGION_PERIPH_1;
  SAU->RBAR = (PERIPHERALS_BASE_NS_START & SAU_RBAR_BADDR_Msk);
  SAU->RLAR = (PERIPHERALS_BASE_NS_END & SAU_RLAR_LADDR_Msk)
              | SAU_RLAR_ENABLE_Msk;
  /* Configure the peripherals space 2 to access package information */
  SAU->RNR  = TFM_NS_REGION_PERIPH_2;
  SAU->RBAR = (PACKAGE_BASE & SAU_RBAR_BADDR_Msk);
  SAU->RLAR = ((PACKAGE_BASE + 0xfff) & SAU_RLAR_LADDR_Msk)
              | SAU_RLAR_ENABLE_Msk;
  /* Force memory writes before continuing */
  __DSB();
  /* Flush and refill pipeline with updated permissions */
  __ISB();

  /* Enable SAU */
  TZ_SAU_Enable();

  /* Lock SAU config */
  __HAL_RCC_SYSCFG_CLK_ENABLE();
  SYSCFG->CSLCKR |= SYSCFG_CSLCKR_LOCKSAU;
}
void  unsecure_sram1(uint32_t start, uint32_t end);
void  unsecure_sram2(uint32_t start, uint32_t end);
void  lock_sram_config(uint32_t MemBaseAddress);

/*------------------- Memory configuration functions -------------------------*/
void  unsecure_sram1(uint32_t start, uint32_t end)
{

  MPCBB_ConfigTypeDef MPCBB_desc;
  uint32_t regwrite = 0xffffffff;
  uint32_t index;
  uint32_t block_start = (start - 0x20000000) / (256);
  uint32_t block_end = block_start + ((end - start) + 1) / (256);

  if (start & 0xff)
    /*  Check alignment to avoid further problem  */
    /*  FIX ME  */
    while (1);

  if (HAL_GTZC_MPCBB_GetConfigMem(SRAM1_BASE, &MPCBB_desc) != HAL_OK)
  {
    /* FIX ME */
    while (1);
  }

  for (index = 0; index < 768; index++)
  {
    /* clean register on index aligned */
    if (!(index & 0x1f))
    {
      regwrite = 0xffffffff;
    }
    if ((index >= block_start) && (index < block_end))
    {
      regwrite = regwrite & ~(1 << (index & 0x1f));
    }
    /* write register when 32 sub block are set  */
    if ((index & 0x1f) == 0x1f)
    {
      MPCBB_desc.AttributeConfig.MPCBB_SecConfig_array[index >> 5] = regwrite;
    }
  }
  if (HAL_GTZC_MPCBB_ConfigMem(SRAM1_BASE, &MPCBB_desc) != HAL_OK)
    /* FIX ME */
    while (1);

}

void  unsecure_sram2(uint32_t start, uint32_t end)
{

  MPCBB_ConfigTypeDef MPCBB_desc;
  uint32_t regwrite = 0xffffffff;
  uint32_t index;
  uint32_t block_start = (start - 0x30030000) / (256);
  uint32_t block_end = block_start + ((end - start) + 1) / (256);

  if (start & 0xff)
    /*  Check alignment to avoid further problem  */
    /*  FIX ME  */
    while (1);

  if (HAL_GTZC_MPCBB_GetConfigMem(SRAM2_BASE, &MPCBB_desc) != HAL_OK)
  {
    /* FIX ME */
    while (1);
  }

  for (index = 0; index < 256; index++)
  {
    /* clean register on index aligned */
    if (!(index & 0x1f))
    {
      regwrite = 0xffffffff;
    }
    if ((index >= block_start) && (index < block_end))
    {
      regwrite = regwrite & ~(1 << (index & 0x1f));
    }
    /* write register when 32 sub block are set  */
    if ((index & 0x1f) == 0x1f)
    {
      MPCBB_desc.AttributeConfig.MPCBB_SecConfig_array[index >> 5] = regwrite;
    }
  }
  if (HAL_GTZC_MPCBB_ConfigMem(SRAM2_BASE, &MPCBB_desc) != HAL_OK)
    /* FIX ME */
    while (1);

}

void  lock_sram_config(uint32_t MemBaseAddress)
{
  MPCBB_ConfigTypeDef MPCBB_desc;
  uint32_t index;
  if (HAL_GTZC_MPCBB_GetConfigMem(MemBaseAddress, &MPCBB_desc) != HAL_OK)
    /* FIX ME */
    while (1);

  for (index = 0; index < GTZC_MCPBB_NB_LCK_VCTR_REG_MAX; index ++)
  {
    MPCBB_desc.AttributeConfig.MPCBB_LockConfig_array[index] = 0xffffffff;
  }
  if (HAL_GTZC_MPCBB_ConfigMem(MemBaseAddress, &MPCBB_desc) != HAL_OK)
    /* FIX ME */
    while (1);
}

/* -------------------------------------------------------------------------
 * mpc_init_cfg
 * Configura el MPC (Memory Protection Controller) y las seguridades de los
 * perifericos via GTZC. Lo relevante para esta aplicacion:
 *   - Marca el ADC y el SPI1 como NO SEGUROS para que el codigo no seguro
 *     (la app BLE y el ADC) pueda usarlos.
 *   - Mantiene RNG, HASH, PKA y AES como seguros (uso del mundo Secure).
 *   - Define la RAM no segura en SRAM1 y reserva SRAM2 para el mundo seguro.
 * ------------------------------------------------------------------------- */
void mpc_init_cfg(void)
{
  /* Enable GTZC clock */
  __HAL_RCC_GTZC_CLK_ENABLE();
  /* assume non secure ram is only in SRAM 1 , SRAM 2 is reserved for secure */
  unsecure_sram1(NS_DATA_START, NS_DATA_START + NS_DATA_SIZE - 1);
  lock_sram_config(SRAM1_BASE);
  lock_sram_config(SRAM2_BASE);

  /*  use sticky bit to lock all SRAM config  */
  /*  enable interruption on illegal access on FLASH */
  HAL_GTZC_TZIC_EnableIT(GTZC_PERIPH_FLASH);

  /* ADC, I2C1, SPI1, DMA1 y DMAMUX1 pasan al Mundo
   * Seguro. Marcar DMA1 como SEC es necesario para que el DMA genere accesos
   * seguros y pueda escribir los buffers del IMU en RAM segura (SRAM2). */
  HAL_GTZC_TZSC_ConfigPeriphAttributes(GTZC_PERIPH_ADC,     GTZC_TZSC_PERIPH_SEC | GTZC_TZSC_PERIPH_NPRIV);
  HAL_GTZC_TZSC_ConfigPeriphAttributes(GTZC_PERIPH_SPI1,    GTZC_TZSC_PERIPH_SEC | GTZC_TZSC_PERIPH_NPRIV);
  HAL_GTZC_TZSC_ConfigPeriphAttributes(GTZC_PERIPH_I2C1,    GTZC_TZSC_PERIPH_SEC | GTZC_TZSC_PERIPH_NPRIV);
  HAL_GTZC_TZSC_ConfigPeriphAttributes(GTZC_PERIPH_DMA1,    GTZC_TZSC_PERIPH_SEC | GTZC_TZSC_PERIPH_NPRIV);
  HAL_GTZC_TZSC_ConfigPeriphAttributes(GTZC_PERIPH_DMAMUX1, GTZC_TZSC_PERIPH_SEC | GTZC_TZSC_PERIPH_NPRIV);

  /* Configure Secure peripherals */
  HAL_GTZC_TZSC_ConfigPeriphAttributes(GTZC_PERIPH_RNG, GTZC_TZSC_PERIPH_SEC | GTZC_TZSC_PERIPH_NPRIV);
#if (defined (MBEDTLS_SHA256_C) && defined (MBEDTLS_SHA256_ALT)) || \
    (defined (MBEDTLS_SHA1_C) && defined (MBEDTLS_SHA1_ALT)) || \
    (defined (MBEDTLS_MD5_C) && defined (MBEDTLS_MD5_ALT))
  HAL_GTZC_TZSC_ConfigPeriphAttributes(GTZC_PERIPH_HASH, GTZC_TZSC_PERIPH_SEC | GTZC_TZSC_PERIPH_NPRIV);
#endif
#if (defined (MBEDTLS_ECP_C) && defined (MBEDTLS_ECP_ALT)) || \
    (defined (MBEDTLS_ECDSA_C) && (defined (MBEDTLS_ECDSA_SIGN_ALT) || defined (MBEDTLS_ECDSA_VERIFY_ALT)))
  HAL_GTZC_TZSC_ConfigPeriphAttributes(GTZC_PERIPH_PKA, GTZC_TZSC_PERIPH_SEC | GTZC_TZSC_PERIPH_NPRIV);
#endif
#if (defined (MBEDTLS_AES_C) && defined (MBEDTLS_AES_ALT)) || \
    (defined (MBEDTLS_GCM_C) && defined (MBEDTLS_GCM_ALT)) || \
    (defined (MBEDTLS_CCM_C) && defined (MBEDTLS_CCM_ALT))
  HAL_GTZC_TZSC_ConfigPeriphAttributes(GTZC_PERIPH_AES, GTZC_TZSC_PERIPH_SEC | GTZC_TZSC_PERIPH_NPRIV);
#endif

  /* Add barriers to assure the MPC configuration is done before continue
   * the execution.
   */
  __DSB();
  __ISB();
}


/*---------------------- PPC configuration functions -------------------------*/

/* -------------------------------------------------------------------------
 * ppc_init_cfg
 * Configura el acceso de los perifericos al mundo no seguro. Para esta
 * aplicacion lo esencial es:
 *   - pinmux_conf_init_ns(): pone todos los puertos GPIO como no seguros
 *     (SECCFGR=0), necesario para que la app maneje LEDs, boton, SPI e I2C.
 *   - Marca como NO SEGURAS las lineas EXTI 6 (PG6 = BLE_INT del modulo BLE)
 *     y 13 (PC13 = boton USER). Sin esto, sus interrupciones se quedarian en
 *     el mundo seguro y nunca llegarian a los handlers de la app.
 * ------------------------------------------------------------------------- */
void ppc_init_cfg(void)
{
  /*  pinmux is secured after reset : configure all pin mux as non secure*/
  pinmux_conf_init_ns();
  /* Re-securizamos los pines de los perifericos que pasan al Mundo Seguro
   * (ADC, I2C, boton, LED rojo, SPI1/BLE). */
  pinmux_conf_secure();

  /* Las lineas EXTI 6 (PG6, BLE_INT) y 13 (PC13,
   * boton USER) deben ser SEGURAS para que sus interrupciones se atiendan en
   * el Mundo Seguro. EXTI->SECCFGR1: bit N controla la linea N (1 = seguro).
   * Tras reset ya son seguras; lo fijamos de forma explicita. */
  __HAL_RCC_SYSCFG_CLK_ENABLE();
  EXTI->SECCFGR1 |= (EXTI_SECCFGR1_SEC6 | EXTI_SECCFGR1_SEC13);
}


void ppc_clear_irq(void)
{
  /*  fix me : not implemented yet */

}

void tfm_spm_hal_init_debug(void)
{
  /*  debug is available  only with RDP 0 for secure*/
}
