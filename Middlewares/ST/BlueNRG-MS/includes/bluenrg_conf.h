/**
  ******************************************************************************
  * @file    bluenrg_conf.h
  * @brief   Fichero de configuracion de la pila BlueNRG-MS.
  *
  *          Generado a partir de bluenrg_conf_template.h y adaptado para
  *          el proyecto TFM sobre la STM32L562E-DK.
  *
  *          Cambios respecto a la plantilla:
  *            - Se incluye "stm32l5xx_hal.h" (aporta CMSIS: __get_PRIMASK,
  *              __disable_irq, __set_PRIMASK, que necesita ble_list.c).
  *            - HCI_READ_PACKET_SIZE y HCI_MAX_PAYLOAD_SIZE a 128 bytes
  *              (adecuado para mensajes de texto cortos y datos de sensores).
  *            - DEBUG desactivado (0) para no contaminar la UART del proyecto.
  *
  *          Donde colocarlo: NonSecure/Inc/
  *          (esa carpeta ya esta en los include paths con -I../../../NonSecure/Inc)
  ******************************************************************************
  */
#ifndef BLUENRG_CONF_H
#define BLUENRG_CONF_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include <string.h>

/* HAL de la familia STM32L5. Necesario para que ble_list.c pueda usar
 * las funciones CMSIS de acceso al PRIMASK: __get_PRIMASK, __disable_irq,
 * __set_PRIMASK. Sin este include, esas llamadas dan "implicit declaration". */
#include "stm32l5xx_hal.h"

/* --- Depuracion ----------------------------------------------------------- */
/* 0 = sin mensajes de debug de la pila BLE (no interfiere con printf UART). */
#define DEBUG                       0

/* 0 = sin volcado CSV por SPI (solo necesario para el analizador GUI de ST). */
#define PRINT_CSV_FORMAT            0

/* --- Tamanos de buffer HCI ------------------------------------------------ */
/* Bytes reservados para el paquete de lectura HCI (respuesta del modulo).
 * 128 bytes es suficiente para los mensajes del modo monitor. */
#define HCI_READ_PACKET_SIZE        128

/* Bytes maximos del payload HCI (datos de usuario por paquete). */
#define HCI_MAX_PAYLOAD_SIZE        128

/* --- Parametros de escaneo BLE ------------------------------------------- */
/* Intervalo de escaneo: N x 0.625 ms.
 * Solo relevante si el dispositivo actua como Central/Observer (no es el caso). */
#define SCAN_P                      16384
#define SCAN_L                      16384

/* --- Parametros de conexion BLE ------------------------------------------ */
/* Supervision timeout: N x 10 ms. 60 x 10 = 600 ms. */
#define SUPERV_TIMEOUT              60

/* Intervalo de conexion minimo/maximo: N x 1.25 ms. 40 x 1.25 = 50 ms. */
#define CONN_P1                     40
#define CONN_P2                     40

/* Longitud minima/maxima del evento de conexion: N x 0.625 ms. */
#define CONN_L1                     2000
#define CONN_L2                     2000

/* --- Parametros de advertising ------------------------------------------- */
/* Tipo de advertising conectable no dirigido (ADV_IND definido en bluenrg_gap.h). */
#define ADV_DATA_TYPE               ADV_IND

/* Intervalo de advertising: N x 0.625 ms.
 * Min: 2048 x 0.625 = 1280 ms.  Max: 4096 x 0.625 = 2560 ms. */
#define ADV_INTERV_MIN              2048
#define ADV_INTERV_MAX              4096

/* --- Parametros L2CAP ---------------------------------------------------- */
#define L2CAP_INTERV_MIN            9
#define L2CAP_INTERV_MAX            20
#define L2CAP_TIMEOUT_MULTIPLIER    600

/* --- Timeout por defecto de los comandos HCI (ms) ------------------------- */
#define HCI_DEFAULT_TIMEOUT_MS      1000

/* --- Macros de memoria (la pila las usa internamente) --------------------- */
#define BLUENRG_memcpy              memcpy
#define BLUENRG_memset              memset

/* --- Macros de impresion (desactivadas) ----------------------------------- */
#if (DEBUG == 1)
  #define PRINTF(...)               printf(__VA_ARGS__)
#else
  #define PRINTF(...)
#endif

#if PRINT_CSV_FORMAT
  #include <stdio.h>
  #define PRINT_CSV(...)            printf(__VA_ARGS__)
  void print_csv_time(void);
#else
  #define PRINT_CSV(...)
#endif

#ifdef __cplusplus
}
#endif

#endif /* BLUENRG_CONF_H */