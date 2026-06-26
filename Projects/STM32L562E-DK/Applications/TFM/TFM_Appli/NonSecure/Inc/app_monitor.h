/* =========================================================================
 * @file    app_monitor.h
 * @brief   Interfaz pública del modo de monitorización autónoma.
 *
 *          Gestiona de forma no bloqueante:
 *          - Lectura ADC cada 2000 ms (buffer circular 10 muestras)
 *          - Lectura IMU cada 1000 ms (detección posición)
 *          - Parpadeo LED verde cada 500 ms
 *          - LED rojo: controlado por EXTI13 (ya activo en app_gpio)
 *          - Impresión automática de mensajes y media ADC
 * ========================================================================= */
#ifndef APP_MONITOR_H
#define APP_MONITOR_H

#include "stm32l5xx_hal.h"

/* --- Umbrales de iluminación -------------------------------------------- */
#define MONITOR_LIGHT_LOW_PCT       20U   /* < 20% → "Muy oscuro"          */
#define MONITOR_LIGHT_HIGH_PCT      80U   /* > 80% → "Mucha iluminación"   */

/* --- Umbrales de posición (acelerómetro Z en mili-g) ------------------- */
/* La gravedad terrestre equivale a ~1000 mili-g sobre el eje perpendicular */
/* al suelo. Se usa histéresis para evitar mensajes intermitentes.           */
#define MONITOR_HORIZ_THRESH_MG     1000   /* |acc_z| > 800 mg → horizontal */
#define MONITOR_VERT_THRESH_MG      400   /* |acc_z| < 300 mg → vertical   */

/* --- Periodos de muestreo ------------------------------------------------ */
#define MONITOR_ADC_PERIOD_MS      2000U    // 2 seg
#define MONITOR_IMU_PERIOD_MS      1000U    // 1 seg
#define MONITOR_LED_PERIOD_MS       500U    // 500 ms

/* --- Tamaño del buffer circular ADC ------------------------------------- */
#define MONITOR_ADC_BUF_SIZE        10U      // Media de últimas 10 lecturas

/* --- Funciones públicas -------------------------------------------------- */

/**
 * @brief  Muestra el submenú de monitorización y entra en el bucle
 *         no bloqueante hasta que el usuario pulsa 'x'.
 * @note   Requiere que APP_GPIO_Init() (LED verde, NS) y SECURE_Periph_Init()
 *         (ADC + IMU + boton, Mundo Seguro) hayan sido llamados desde main().
 *         El BLE se arranca dentro de este modo via SECURE_BLE_Init().
 */
void APP_Monitor_Run(void);

#endif /* APP_MONITOR_H */
