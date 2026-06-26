/**
  ******************************************************************************
  * @file    main.c
  * @author  MCD Application Team
  * @brief   Main application file.
  *          This application demonstrates Firmware Update, protections
  *          and crypto testing functionalities.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2017 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "com.h"
#include "common.h"
#include "flash_layout.h"

/* Módulos de la aplicación */
#include "app_gpio.h"          /* LED verde (No Seguro)                      */
#include "app_imu.h"           /* menus IMU (usan veneers SECURE_IMU_*)      */
#include "app_adc.h"           /* menu ADC (usa veneer SECURE_ADC_Read)      */
#include "app_monitor.h"
#include "app_fwupdate.h"       /* opcion 0: cargador de firmware por BLE     */
#include "secure_app_nsc.h"    /* veneers NSC: SECURE_Periph_Init, BLE, etc. */

/* Avoids the semihosting issue */
#if defined (__ARMCC_VERSION) && (__ARMCC_VERSION >= 6010050)
__asm("  .global __ARM_use_no_argv\n");
#endif

#include "test_protections.h"
#include "fw_update_app.h"
#include "tfm_app.h"

/** @defgroup  USER_APP  exported variable
   * @{
  */
#ifdef __ICCARM__
__no_init volatile uint32_t TestNumber;
#else
volatile uint32_t TestNumber  __attribute__((section(".bss.NoInit"))) ;
#endif
/** @addtogroup USER_APP User App Example
  * @{
  */


/** @addtogroup USER_APP_COMMON Common
  * @{
  */

/* Private typedef -----------------------------------------------------------*/
/* Private define ------------------------------------------------------------*/

#define USER_APP_NBLINKS  ((uint8_t) 1U)
/* Private macro -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
const char *pUserAppId;
const char UserAppId[] = "V1";

/* Private function prototypes -----------------------------------------------*/
void Error_Handler_NS(void);

static void uart_putc(unsigned char c)
{
  COM_Transmit(&c, 1, 1000U);
}

/* Redirects printf to TFM_DRIVER_STDIO in case of ARMCLANG*/
#if defined(__ARMCC_VERSION)
FILE __stdout;

/* __ARMCC_VERSION is only defined starting from Arm compiler version 6 */
int fputc(int ch, FILE *f)
{
  /* Send byte to USART */
  uart_putc(ch);

  /* Return character written */
  return ch;
}
#elif defined(__GNUC__)
/* Redirects printf to TFM_DRIVER_STDIO in case of GNUARM */
int _write(int fd, char *str, int len)
{
  int i;

  for (i = 0; i < len; i++)
  {
    /* Send byte to USART */
    uart_putc(str[i]);
  }

  /* Return the number of characters written */
  return len;
}
#elif defined(__ICCARM__)
int putchar(int ch)
{
    /* Send byte to USART */
    uart_putc(ch);

    /* Return character written */
    return ch;
}
#endif /*  __GNUC__ */

/* -------------------------------------------------------------------------
 * FW_APP_PrintMainMenu (privada)
 * Imprime por UART el menu principal con todas las opciones disponibles.
 * ------------------------------------------------------------------------- */
static void FW_APP_PrintMainMenu(void)
{
  printf("\r\n=================== Main Menu ============================\r\n\n");
  printf("  Test Protections -------------------------------------- 1\r\n\n");
  printf("  Test TFM ---------------------------------------------- 2\r\n\n");
  printf("  Blink Green LED --------------------------------------- 3\r\n\n");
  printf("  Turn ON/OFF red LED ----------------------------------- USER Button\r\n\n");
#if !defined(TFM_EXTERNAL_FLASH_ENABLE)
  printf("  Download a new Fw Image ------------------------------- 8\r\n\n");
#endif
  printf("  Calibrate Gyroscope ----------------------------------- 4\r\n\n");
  printf("  Read IMU sensor (LSM6DSO) ----------------------------- 5\r\n\n");
  printf("  Read photoresistor ADC (PA0) -------------------------- 6\r\n\n");
  printf("  App Monitor ------------------------------------------- 7\r\n\n");
  printf("  Update firmware via BLE ------------------------------- 0\r\n\n");
  printf("  Selection :\r\n\n");
}

/* -------------------------------------------------------------------------
 * FW_APP_Run (privada)
 * Bucle principal de la aplicacion no segura. En cada vuelta lee una tecla
 * por UART (con timeout) y la despacha a la opcion correspondiente del menu.
 * El BLE solo se activa dentro de la opcion 7 (Aplicacion Monitor).
 * Nunca retorna.
 * ------------------------------------------------------------------------- */
static void FW_APP_Run(void)
{
  uint8_t key = 0U;
  FW_APP_PrintMainMenu();

  while (1U)
  {
    COM_Flush();
    if (COM_Receive(&key, 1U, RX_TIMEOUT) == HAL_OK)
    {
      switch (key)
      {
        case '1': TEST_PROTECTIONS_Run();         break;
        case '2': tfm_app_menu();                 break;
        case '3': APP_GPIO_BlinkGreenMenu();      break;
#if !defined(TFM_EXTERNAL_FLASH_ENABLE)
        case '8': FW_UPDATE_Run();                break;
#endif
        case '4': APP_IMU_CalibrateGyroMenu();    break;
        case '5': APP_IMU_ReadMenu();             break;
        case '6': APP_ADC_PhotoresistorMenu();    break;
        case '7': APP_Monitor_Run();			  break;
        case '0': APP_FwUpdate_BLE();             break;
        default:  printf("Invalid Number !\r");   break;
      }
      FW_APP_PrintMainMenu();
    }
  }
}

/**
  * @brief  Main program
  * @param  None
  * @retval None
  */
/* -------------------------------------------------------------------------
 * main
 * Punto de entrada de la aplicacion NO SEGURA (se ejecuta despues de que el
 * bootloader TF-M arranque y salte al mundo no seguro). Inicializa el HAL y
 * todos los modulos de la aplicacion (GPIO, UART, IMU, ADC y la pila BLE) y
 * entra en el bucle del menu principal.
 * ------------------------------------------------------------------------- */
int main(int argc, char **argv)
/*int main(void) */
{
  /*  set example to const : this const changes in binary without rebuild */
  pUserAppId = UserAppId;

  /* STM32L5xx HAL library initialization:
  - Systick timer is configured by default as source of time base, but user
  can eventually implement his proper time base source (a general purpose
  timer for example or other time source), keeping in mind that Time base
  duration should be kept 1ms since PPP_TIMEOUT_VALUEs are defined and
  handled in milliseconds basis.
  - Set NVIC Group Priority to 3
  - Low Level Initialization
  */

  /* Initialize HAL */
  HAL_Init();

  /* Inicialización de módulos de la aplicación */
  APP_GPIO_Init();

  /* Configure Communication module */
  COM_Init();

  /* test if an automatic test protection is launched */
  if (TestNumber & TEST_PROTECTION_MASK)
  {
    TEST_PROTECTIONS_Run_SecUserMem();
  }

  /* La inicializacion de los perifericos seguros (boton/LED rojo, ADC, IMU) se
   * realiza en el arranque seguro (tfm_spm_hal_nvic_interrupt_enable en
   * Secure/Src/spm_hal.c). El NS los maneja despues por los veneers NSC. */

  printf("\r\n======================================================================");
  printf("\r\n=              (C) COPYRIGHT 2026 STMicroelectronics                 =");
  printf("\r\n=                                                                    =");
  printf("\r\n=                          User App #%s                               =", pUserAppId);
  printf("\r\n======================================================================");
  printf("\r\n\r\n");

  /* User App firmware runs*/
  FW_APP_Run();

  while (1U)
  {
  }

}

void Error_Handler_NS(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */

  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* User can add his own implementation to report the file name and line number,
   ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */

  /* Infinite loop */
  while (1U)
  {
  }
}
#endif

  /**
    * @}
  */

  /**
    * @}
  */
