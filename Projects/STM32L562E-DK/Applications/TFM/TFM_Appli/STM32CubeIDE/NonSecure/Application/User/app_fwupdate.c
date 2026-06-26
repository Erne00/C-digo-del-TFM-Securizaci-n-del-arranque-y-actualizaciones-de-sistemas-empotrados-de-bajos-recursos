/* =========================================================================
 * @file    app_fwupdate.c
 * @brief   Menu (No Seguro) del cargador de firmware por BLE.
 *
 *          El NS arranca el modo cargador con SECURE_FwUpd_Start, bombea la pila
 *          BLE con SECURE_BLE_Process y consulta el progreso con
 *          SECURE_FwUpd_GetStatus.
 *          La recepcion (GATT) y la programacion del slot OSPI + magic trailer
 *          ocurren en el Mundo Seguro. Al completar, 'r' reinicia para que
 *          MCUboot instale.
 * ========================================================================= */
#include "app_fwupdate.h"
#include "secure_app_nsc.h"   /* veneers SECURE_FwUpd_* + SECURE_BLE_Process   */
#include "com.h"
#include "stm32l5xx_hal.h"
#include <stdio.h>
#include <stdint.h>

static const char *fwu_state_str(uint32_t s)
{
  switch (s)
  {
    case 0U: return "inactivo";
    case 1U: return "advertising (esperando conexion BLE)";
    case 2U: return "conectado (esperando START del host)";
    case 3U: return "recibiendo datos";
    case 4U: return "programando flash";
    case 5U: return "imagen completada";
    case 6U: return "ERROR";
    default: return "?";
  }
}

void APP_FwUpdate_BLE(void)
{
  SecureFwuStatus_t st;
  uint32_t prev_state = 0xFFFFFFFFUL;
  uint32_t prev_done;
  uint32_t last_print;
  uint8_t  key  = 0U;
  uint8_t  exit = 0U;

  printf("\r\n===== Cargador de firmware por BLE (Veneers NSC) ========\r\n\n");
  printf("  Envia el binario firmado desde el host por BLE (L562-BLE).\r\n");
  printf("  Reiniciar e instalar (MCUboot) ----------------------- r\r\n");
  printf("  Volver al menu principal ----------------------------- x\r\n\n");
  printf("  Iniciando BLE en el Mundo Seguro (puede tardar ~1-2 s)...\r\n\n");

  SECURE_FwUpd_Start();   /* veneer: levanta el BLE y entra en modo cargador */

  (void)SECURE_FwUpd_GetStatus(&st);
  prev_done  = st.done_seq;
  last_print = HAL_GetTick();

  while (exit == 0U)
  {
    uint32_t now = HAL_GetTick();

    SECURE_BLE_Process();                    /* bombea la pila BLE */
    if (SECURE_FwUpd_GetStatus(&st) != HAL_OK) break;

    /* Cambios de estado. */
    if (st.state != prev_state)
    {
      prev_state = st.state;
      printf("  [FWU] Estado: %s", fwu_state_str(prev_state));
      if (prev_state == 6U) printf(" (codigo %lu)", (unsigned long)st.err);
      printf("\r\n");
    }

    /* Progreso mientras se reciben datos (cada 500 ms). */
    if ((st.state == 3U) && ((now - last_print) >= 500U))
    {
      uint32_t pct = (st.size != 0U) ? ((st.received * 100U) / st.size) : 0U;
      last_print = now;
      printf("  [FWU] %s: %lu / %lu bytes (%lu%%)\r\n",
             (st.image == 0U) ? "Segura" : "No Segura",
             (unsigned long)st.received, (unsigned long)st.size,
             (unsigned long)pct);
    }

    /* Imagen completada (programada + magic trailer). */
    if (st.done_seq != prev_done)
    {
      prev_done = st.done_seq;
      printf("  [FWU] Imagen %s PROGRAMADA en el slot + magic trailer (%lu bytes).\r\n",
             (st.image == 0U) ? "Segura" : "No Segura",
             (unsigned long)st.received);
      printf("  [FWU] Envia la otra imagen si falta, o pulsa 'r' para REINICIAR e instalar.\r\n");
    }

    COM_Flush();
    if (COM_Receive(&key, 1U, 5U) == HAL_OK)
    {
      if (key == 'x') exit = 1U;
      else if (key == 'r')
      {
        printf("\r\n  [FWU] Reiniciando para instalar via MCUboot...\r\n");
        SECURE_FwUpd_Stop();
        HAL_Delay(100);
        NVIC_SystemReset();
      }
    }
  }

  SECURE_FwUpd_Stop();
  printf("\r\n  [FWU] Cargador BLE detenido.\r\n\n");
}
