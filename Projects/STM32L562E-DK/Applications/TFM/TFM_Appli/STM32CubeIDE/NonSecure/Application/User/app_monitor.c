/* =========================================================================
 * @file    app_monitor.c
 * @brief   Modo "App Monitor" (opcion 7) implementado con veneers NSC.
 *
 *          El bucle de orquestacion vive en el NS y llama a los veneers del
 *          Mundo Seguro (bajo TFM_LVL=1 corren privilegiados): SECURE_ADC_Read,
 *          SECURE_IMU_*, SECURE_BLE_*. El NS imprime por UART y parpadea el LED
 *          verde (PG12).
 *
 *          - ADC (fotorresistor): cada 2 s; media de las ultimas muestras.
 *          - IMU (DMA): cada 1 s; deteccion de posicion por acc_z.
 *          - LED verde: parpadeo cada 500 ms.
 *          - BLE: SECURE_BLE_Process() en cada vuelta; notificaciones por
 *            caracteristicas (texto, luz, posicion) y control del LED rojo.
 * ========================================================================= */
#include "app_monitor.h"
#include "app_gpio.h"          /* LED verde (No Seguro)                      */
#include "secure_app_nsc.h"    /* veneers SECURE_* + ADC/IMU structs         */
#include "com.h"

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define MON_MSG_MAX   20

typedef enum { POS_UNKNOWN = 0, POS_HORIZONTAL, POS_VERTICAL, POS_INCLINADA } MonitorPos_t;

static uint32_t     s_adc_buf[MONITOR_ADC_BUF_SIZE];
static uint8_t      s_adc_count = 0U;
static uint8_t      s_adc_idx   = 0U;
static uint8_t      s_prev_low  = 0U;
static uint8_t      s_prev_high = 0U;
static MonitorPos_t s_prev_pos  = POS_UNKNOWN;
static uint8_t      s_ble_started = 0U;

/* --- Luz: media por lote + evaluacion con histeresis --- */
static void Monitor_ADC(uint32_t light_pct)
{
  s_adc_buf[s_adc_idx] = light_pct;
  s_adc_idx = (uint8_t)((s_adc_idx + 1U) % MONITOR_ADC_BUF_SIZE);
  if (s_adc_count < MONITOR_ADC_BUF_SIZE) s_adc_count++;

  /* Media -> caracteristica de luz (0003) + texto (0002). */
  {
    uint32_t sum = 0U, i, avg;
    char msg[MON_MSG_MAX + 1];
    for (i = 0U; i < s_adc_count; i++) sum += s_adc_buf[i];
    avg = sum / s_adc_count;
    snprintf(msg, sizeof(msg), "ADC media:%lu%%", (unsigned long)avg);
    printf("  [ADC] Media: %lu%%\r\n", (unsigned long)avg);
    SECURE_BLE_SendMessage(msg);
    SECURE_BLE_UpdateLight((avg > 100U) ? 100U : avg);
  }

  /* Histeresis: avisa solo en los cambios de estado. */
  {
    uint8_t is_low  = (light_pct < MONITOR_LIGHT_LOW_PCT)  ? 1U : 0U;
    uint8_t is_high = (light_pct > MONITOR_LIGHT_HIGH_PCT) ? 1U : 0U;
    char msg[MON_MSG_MAX + 1];

    if (is_low && !s_prev_low)
    { printf("  [LUZ] Muy oscuro (%lu%%)\r\n", (unsigned long)light_pct);
      snprintf(msg, sizeof(msg), "LUZ:oscuro %lu%%", (unsigned long)light_pct);
      SECURE_BLE_SendMessage(msg); }
    else if (!is_low && s_prev_low)
    { printf("  [LUZ] Iluminacion normal (%lu%%)\r\n", (unsigned long)light_pct);
      SECURE_BLE_SendMessage("LUZ:normal"); }
    if (is_high && !s_prev_high)
    { printf("  [LUZ] Mucha iluminacion (%lu%%)\r\n", (unsigned long)light_pct);
      snprintf(msg, sizeof(msg), "LUZ:mucha %lu%%", (unsigned long)light_pct);
      SECURE_BLE_SendMessage(msg); }
    else if (!is_high && s_prev_high)
    { printf("  [LUZ] Iluminacion normal (%lu%%)\r\n", (unsigned long)light_pct);
      SECURE_BLE_SendMessage("LUZ:normal"); }

    s_prev_low = is_low; s_prev_high = is_high;
  }
}

/* --- Posicion por el eje Z del acelerometro --- */
static void Monitor_Position(const IMU_DataTypeDef *d)
{
  int32_t      absz = (d->acc_z < 0) ? -d->acc_z : d->acc_z;
  MonitorPos_t pos;

  if      (absz > MONITOR_HORIZ_THRESH_MG) pos = POS_HORIZONTAL;
  else if (absz < MONITOR_VERT_THRESH_MG)  pos = POS_VERTICAL;
  else                                     pos = POS_INCLINADA;

  if (pos != s_prev_pos)
  {
    const char *str; uint8_t code; char msg[MON_MSG_MAX + 1];
    if      (pos == POS_HORIZONTAL) { str = "HORIZONTAL"; code = 1U; }
    else if (pos == POS_VERTICAL)   { str = "VERTICAL";   code = 2U; }
    else                            { str = "INCLINADA";  code = 3U; }

    printf("  [IMU] Placa en posicion %s\r\n", str);
    snprintf(msg, sizeof(msg), "POS:%s", str);
    SECURE_BLE_SendMessage(msg);
    SECURE_BLE_UpdatePosition(code);
    s_prev_pos = pos;
  }
}

/* -------------------------------------------------------------------------
 * APP_Monitor_Run  (opcion 7)
 * ------------------------------------------------------------------------- */
void APP_Monitor_Run(void)
{
  uint32_t tick_adc, tick_imu, tick_led;
  uint8_t  key = 0U, exit = 0U, imu_pending = 0U;

  printf("\r\n");
  printf("  ============================================================\r\n");
  printf("  App Monitor (Veneers NSC)\r\n");
  printf("  ============================================================\r\n");
  printf("  ADC cada 2 s | IMU cada 1 s | LED verde 500 ms | BLE L562-BLE\r\n");
  printf("  Mensajes: solo cuando cambia el estado\r\n");
  printf("  Volver al menu principal ............... x\r\n");
  printf("  ============================================================\r\n\n");

  s_adc_count = 0U; s_adc_idx = 0U;
  s_prev_low = 0U; s_prev_high = 0U; s_prev_pos = POS_UNKNOWN;

  /* Arranca la pila BLE la primera vez; despues solo relanza el advertising. */
  if (!s_ble_started)
  {
    printf("  Iniciando BLE (puede tardar ~1-2 s)...\r\n");
    if (SECURE_BLE_Init() == HAL_OK) s_ble_started = 1U;
    else printf("  [BLE] Error al inicializar la pila BLE\r\n");
  }
  else
  {
    SECURE_BLE_Restart();
  }

  tick_adc = tick_imu = tick_led = HAL_GetTick();
  if (SECURE_IMU_StartReadDMA() == HAL_OK) imu_pending = 1U;

  while (exit == 0U)
  {
    uint32_t now = HAL_GetTick();

    SECURE_BLE_Process();   /* mantiene viva la conexion / procesa escrituras */

    if ((now - tick_led) >= MONITOR_LED_PERIOD_MS)
    { tick_led = now; APP_GPIO_ToggleGreen(); }

    /* IMU: recoge datos si el DMA completo. */
    if (imu_pending && (SECURE_IMU_GetState() == IMU_DATA_READY))
    {
      IMU_DataTypeDef d;
      if (SECURE_IMU_GetData(&d) == HAL_OK) Monitor_Position(&d);
      imu_pending = 0U;
    }
    /* IMU: lanza una lectura cada 1 s. */
    if ((now - tick_imu) >= MONITOR_IMU_PERIOD_MS)
    {
      tick_imu = now;
      if (!imu_pending && (SECURE_IMU_StartReadDMA() == HAL_OK)) imu_pending = 1U;
    }

    /* ADC: lee cada 2 s. */
    if ((now - tick_adc) >= MONITOR_ADC_PERIOD_MS)
    {
      ADC_ResultTypeDef r;
      tick_adc = now;
      if (SECURE_ADC_Read(&r) == HAL_OK) Monitor_ADC(r.light_pct);
    }

    COM_Flush();
    if (COM_Receive(&key, 1U, 5U) == HAL_OK)
      if (key == 'x') exit = 1U;
  }

  HAL_GPIO_WritePin(PORT_GREEN, LED_GREEN, GPIO_PIN_RESET);
  SECURE_BLE_Stop();
  printf("\r\n  [MONITOR] Modo monitor detenido.\r\n\n");
}
