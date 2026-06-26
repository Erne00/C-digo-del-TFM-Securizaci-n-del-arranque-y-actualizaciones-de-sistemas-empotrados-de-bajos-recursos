/* =========================================================================
 * @file    app_adc.c
 * @brief   Menu (No Seguro) de lectura del fotorresistor.
 *
 *          El ADC (PA0/ADC1) vive en el Mundo Seguro y el NS lo lee llamando al
 *          veneer SECURE_ADC_Read(), que bajo TFM_LVL=1 corre privilegiado y
 *          accede al periferico. El resultado vuelve por valor (struct rellenado
 *          por puntero validado en el Seguro con cmse_check_address_range).
 * ========================================================================= */
#include "app_adc.h"
#include "com.h"
#include "secure_app_nsc.h"   /* veneer SECURE_ADC_Read + ADC_ResultTypeDef */
#include <stdio.h>

/* -------------------------------------------------------------------------
 * APP_ADC_PhotoresistorMenu  (opcion 6)
 * Cada 500 ms llama al veneer SECURE_ADC_Read y muestra RAW / mV / % + barra.
 * Sale con 'x'.
 * ------------------------------------------------------------------------- */
void APP_ADC_PhotoresistorMenu(void)
{
  uint8_t  key = 0U, exit = 0U;
  uint32_t last_print = 0U;

  printf("\r\n========== Lectura Fotorresistor (PA0/ADC1_IN5) ==========\r\n\n");
  printf("  Lectura por veneer SECURE_ADC_Read (Mundo Seguro, LVL=1)\r\n\n");
  printf("  Volver al menu principal ----------------------------- x\r\n\n");

  while (exit == 0U)
  {
    uint32_t now = HAL_GetTick();
    if ((now - last_print) >= 500U)
    {
      ADC_ResultTypeDef r;
      last_print = now;

      if (SECURE_ADC_Read(&r) == HAL_OK)
      {
        char bar[21] = "                    ";
        uint32_t filled = r.light_pct / 5U;
        for (uint32_t i = 0U; i < filled && i < 20U; i++)
          bar[i] = '#';
        printf("RAW: %4lu | Tension: %4lu mV | Luz: %3lu%% [%s]\r\n",
               (unsigned long)r.raw, (unsigned long)r.voltage_mv,
               (unsigned long)r.light_pct, bar);
      }
      else
      {
        printf("ERROR: SECURE_ADC_Read fallo\r\n");
      }
    }

    COM_Flush();
    if (COM_Receive(&key, 1U, 10U) == HAL_OK)
      if (key == 'x') exit = 1U;
  }
}
