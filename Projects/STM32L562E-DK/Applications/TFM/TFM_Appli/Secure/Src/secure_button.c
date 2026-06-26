/* =========================================================================
 * @file    secure_button.c
 * @brief   Boton USER (EXTI13) y LED rojo (PD3) en el Mundo Seguro.
 *
 *          Portado desde la parte de boton/LED-rojo de app_gpio.c (NS).
 *          El LED verde (PG12) NO esta aqui: sigue gestionandose en el No
 *          Seguro (app_gpio.c).
 *
 *          TrustZone: la linea EXTI13 se marca SEGURA en target_cfg.c
 *          (EXTI->SECCFGR1) y la IRQ EXTI13_IRQn queda en estado seguro
 *          (NVIC ITNS), de modo que este handler se ejecuta en el Mundo
 *          Seguro. El pin PC13 y el LED rojo PD3 tienen SECCFGR seguro.
 * ========================================================================= */
#include "secure_button.h"

/* --- Constantes privadas ------------------------------------------------- */
#define DEBOUNCE_DELAY_MS  50U

/* --- Estado del LED rojo (lo modifica el callback de la IRQ) ------------- */
static volatile GPIO_PinState led_red_state    = GPIO_PIN_SET;
static volatile uint32_t      last_button_time = 0U;

/* -------------------------------------------------------------------------
 * SEC_BUTTON_Init
 * Configura el LED rojo (PD3, salida push-pull, logica invertida) y el boton
 * USER (PC13, entrada EXTI rising con pull-down). Habilita la IRQ EXTI13.
 * Requiere que los relojes GPIOC/GPIOD y SYSCFG esten activos (se habilitan
 * aqui por seguridad).
 * ------------------------------------------------------------------------- */
void SEC_BUTTON_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_SYSCFG_CLK_ENABLE();

  /* LED ROJO (PD3): salida push-pull con pull-up. Logica invertida:
   * SET = apagado, RESET = encendido. */
  GPIO_InitStruct.Pin   = LED_RED;
  GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull  = GPIO_PULLUP;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(PORT_RED, &GPIO_InitStruct);
  HAL_GPIO_WritePin(PORT_RED, LED_RED, GPIO_PIN_SET);

  /* BOTON USER (PC13): entrada con interrupcion en flanco de subida. */
  GPIO_InitStruct.Pin  = PIN_BUTTON;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;
  HAL_GPIO_Init(PORT_USER_BUTTON, &GPIO_InitStruct);

  /* IRQ EXTI13 (estado seguro, ver target_cfg.c). */
  HAL_NVIC_SetPriority(EXTI13_IRQn, 7, 0);
  HAL_NVIC_EnableIRQ(EXTI13_IRQn);
}

/* --- IRQ Handler y Callback (vector seguro) ------------------------------ */

void EXTI13_IRQHandler(void)
{
  HAL_GPIO_EXTI_IRQHandler(PIN_BUTTON);
}

/* Callback del HAL tras limpiar el flag. Antirrebote por tiempo y toggle del
 * LED rojo. Lo comparte con el modulo BLE (que tambien escribe el LED rojo),
 * por lo que se filtra estrictamente por PIN_BUTTON. */
void HAL_GPIO_EXTI_Rising_Callback(uint16_t GPIO_Pin)
{
  if (GPIO_Pin == PIN_BUTTON)
  {
    uint32_t now = HAL_GetTick();
    if ((now - last_button_time) >= DEBOUNCE_DELAY_MS)
    {
      last_button_time = now;
      led_red_state = (led_red_state == GPIO_PIN_SET)
                      ? GPIO_PIN_RESET
                      : GPIO_PIN_SET;
      HAL_GPIO_WritePin(PORT_RED, LED_RED, led_red_state);
    }
  }
}
