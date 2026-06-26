/* =========================================================================
 * @file    app_gpio.c
 * @brief   Control del LED verde (PG12) en el Mundo NO Seguro.
 *
 *          Tras la migracion TrustZone, este modulo solo gestiona el LED
 *          verde. El LED rojo (PD3) y el boton USER (PC13 / EXTI13) viven
 *          ahora en el Mundo Seguro (Secure/.../secure_button.c), junto con
 *          su interrupcion.
 *
 *          El LED verde (PG12) permanece NO seguro: su bit en GPIOG_S->SECCFGR
 *          queda a 0 (ver pinmux_conf_secure en target_cfg.c, que securiza
 *          PG2-PG6/PG8 del BLE pero deja PG12 fuera).
 * ========================================================================= */
#include "app_gpio.h"
#include "com.h"
#include <stdio.h>

/* --- Constantes privadas ------------------------------------------------- */
#define BLINK_PERIOD_MS    200U   /* periodo de parpadeo del menu del LED      */
#define RX_TIMEOUT         200U   /* timeout de lectura UART en los menus      */

/* -------------------------------------------------------------------------
 * APP_GPIO_Init
 * Configura el LED verde (PG12) como salida. Habilita el reloj de GPIOG y la
 * alimentacion VddIO2 (necesaria para GPIOG). Deja el LED apagado (logica
 * invertida: SET = apagado).
 * ------------------------------------------------------------------------- */
void APP_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  __HAL_RCC_GPIOG_CLK_ENABLE();
  HAL_PWREx_EnableVddIO2();  /* GPIOG necesita VddIO2 activa */

  /* LED VERDE (PG12): salida push-pull sin pull, apagado al inicio. */
  GPIO_InitStruct.Pin   = LED_GREEN;
  GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull  = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(PORT_GREEN, &GPIO_InitStruct);
  HAL_GPIO_WritePin(PORT_GREEN, LED_GREEN, GPIO_PIN_SET);
}

/* -------------------------------------------------------------------------
 * APP_GPIO_BlinkGreenMenu
 * Submenu (opcion 3): parpadeo no bloqueante del LED verde hasta pulsar 'x'.
 * ------------------------------------------------------------------------- */
void APP_GPIO_BlinkGreenMenu(void)
{
  uint8_t  key         = 0U;
  uint8_t  exit        = 0U;
  uint32_t last_toggle = 0U;

  printf("\r\n================== BLINKING LED Menu =====================\r\n\n");
  printf("  Stop blinking ----------------------------------------- x\r\n\n");

  while (exit == 0U)
  {
    uint32_t now = HAL_GetTick();
    if ((now - last_toggle) >= BLINK_PERIOD_MS)
    {
      last_toggle = now;
      HAL_GPIO_TogglePin(PORT_GREEN, LED_GREEN);
    }

    COM_Flush();
    if (COM_Receive(&key, 1U, RX_TIMEOUT) == HAL_OK)
    {
      if (key == 'x')
      {
        HAL_GPIO_WritePin(PORT_GREEN, LED_GREEN, GPIO_PIN_SET); /* apagar al salir */
        exit = 1U;
      }
      else
      {
        printf("Invalid Number !\r");
      }
    }
  }
}

/* -------------------------------------------------------------------------
 * APP_GPIO_ToggleGreen
 * Conmuta el LED verde. La usa el modo monitor para el parpadeo periodico.
 * ------------------------------------------------------------------------- */
void APP_GPIO_ToggleGreen(void)
{
  HAL_GPIO_TogglePin(PORT_GREEN, LED_GREEN);
}
