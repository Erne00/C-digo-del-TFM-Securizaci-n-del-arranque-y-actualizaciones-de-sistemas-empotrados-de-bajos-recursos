/* =========================================================================
 * @file    secure_app_nsc.h
 * @brief   Interfaz Non-Secure Callable (NSC) de la "App Monitor".
 *
 *          Esta cabecera es COMPARTIDA entre el Mundo Seguro y el No Seguro.
 *          Declara las funciones veneer (cmse_nonsecure_entry) que el codigo
 *          NO seguro usa para acceder a los perifericos que ahora viven en el
 *          Mundo Seguro: ADC (fotorresistor), IMU/I2C (LSM6DSO) y BLE
 *          (SPBTLE-RF0). Tambien define las estructuras de datos que cruzan
 *          la frontera.
 *
 *          Reparto de responsabilidades (TrustZone):
 *            - NO seguro: UART (printf/COM) y parpadeo del LED verde (PG12).
 *            - Seguro   : ADC, I2C/IMU, BLE/SPI1, LED rojo (PD3), boton USER
 *                         y TODAS sus interrupciones (EXTI13, EXTI6,
 *                         I2C1_EV/ER, DMA1_Channel1).
 *
 *          Los modulos seguros NO imprimen: devuelven codigos de estado y el
 *          lado NO seguro (app_monitor) realiza los printf.
 * ========================================================================= */
#ifndef SECURE_APP_NSC_H
#define SECURE_APP_NSC_H

#include "stm32l5xx_hal.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Tipos de datos que cruzan la frontera NS <-> S
 * ========================================================================= */

/* Resultado de una conversion del ADC del fotorresistor (PA0 / ADC1_IN5). */
typedef struct
{
  uint32_t raw;          /* Valor crudo 0-4095 (12 bits)       */
  uint32_t voltage_mv;   /* Tension en milivoltios (0-3300 mV) */
  uint32_t light_pct;    /* Porcentaje de iluminacion (0-100%) */
} ADC_ResultTypeDef;

/* Datos del IMU LSM6DSO en unidades fisicas (accel en mg, gyro en mdps). */
typedef struct
{
  int32_t acc_x;   /* Aceleracion eje X en mg     */
  int32_t acc_y;   /* Aceleracion eje Y en mg     */
  int32_t acc_z;   /* Aceleracion eje Z en mg     */
  int32_t gyro_x;  /* Velocidad angular X en mdps */
  int32_t gyro_y;  /* Velocidad angular Y en mdps */
  int32_t gyro_z;  /* Velocidad angular Z en mdps */
} IMU_DataTypeDef;

/* Estados de la maquina de estados del IMU.
 * Se transfiere como uint32_t por los veneers para no depender del tamano
 * de enum (-fshort-enums) al cruzar la frontera. */
typedef enum
{
  IMU_IDLE        = 0U,  /* Sin transferencia en curso, listo          */
  IMU_READING_GYRO,      /* DMA transfiriendo 6 bytes del giroscopio   */
  IMU_READING_ACCEL,     /* DMA transfiriendo 6 bytes del acelerometro */
  IMU_DATA_READY,        /* Datos completos disponibles en el buffer   */
  IMU_ERROR              /* Error en la transferencia DMA o I2C        */
} IMU_StateTypeDef;

/* Longitud maxima del payload de una notificacion BLE (MTU 23 -> 20 utiles).
 * Necesaria en NS para dimensionar los buffers de los mensajes del monitor. */
#define BLE_MSG_MAX_LEN     20U

/* =========================================================================
 * Veneers NSC: inicializacion conjunta de perifericos seguros
 * ========================================================================= */

/* Inicializa, en el Mundo Seguro, el ADC + IMU (I2C/DMA) + boton USER y el
 * LED rojo (con su IRQ EXTI13). Debe llamarse una vez desde main() (NS).
 * Habilita ademas VddIO2 (necesario para GPIOG del BLE). */
HAL_StatusTypeDef SECURE_Periph_Init(void);

/* =========================================================================
 * Veneers NSC: ADC
 * ========================================================================= */

/* Lee el fotorresistor (promediado interno) y rellena *result (puntero NS,
 * validado en el veneer). Devuelve HAL_OK / HAL_ERROR. */
HAL_StatusTypeDef SECURE_ADC_Read(ADC_ResultTypeDef *result);

/* =========================================================================
 * Veneers NSC: IMU (LSM6DSO por I2C1 + DMA1)
 * ========================================================================= */

/* Lanza la lectura DMA no bloqueante (gyro -> accel). */
HAL_StatusTypeDef SECURE_IMU_StartReadDMA(void);

/* Devuelve el estado de la maquina de estados del IMU (ver IMU_StateTypeDef),
 * como uint32_t. */
uint32_t SECURE_IMU_GetState(void);

/* Copia los ultimos datos del IMU a *data (puntero NS validado). Solo valido
 * si el estado es IMU_DATA_READY. */
HAL_StatusTypeDef SECURE_IMU_GetData(IMU_DataTypeDef *data);

/* Calibra el giroscopio (bloqueante, la placa debe estar en reposo). */
HAL_StatusTypeDef SECURE_IMU_CalibrateGyro(void);

/* =========================================================================
 * Veneers NSC: BLE (SPBTLE-RF0 / BlueNRG-MS)
 * ========================================================================= */

/* Arranca la pila BLE completa y deja la placa anunciandose. */
HAL_StatusTypeDef SECURE_BLE_Init(void);

/* Procesa los eventos pendientes de la pila (no bloqueante). */
void SECURE_BLE_Process(void);

/* Envia una cadena ASCII por la caracteristica de mensajes (se trunca a
 * BLE_MSG_MAX_LEN). El puntero NS se valida en el veneer. */
void SECURE_BLE_SendMessage(const char *msg);

/* Actualiza la caracteristica de iluminacion (0-100 %). */
void SECURE_BLE_UpdateLight(uint32_t light_pct);

/* Actualiza la caracteristica de posicion (1=horiz, 2=vert, 3=inclinada). */
void SECURE_BLE_UpdatePosition(uint8_t pos_code);

/* Devuelve 1 si hay un dispositivo conectado, 0 si no. */
uint8_t SECURE_BLE_IsConnected(void);

/* Detiene la actividad BLE (desconecta y para el advertising). */
void SECURE_BLE_Stop(void);

/* Relanza el advertising sin reinicializar la pila. */
void SECURE_BLE_Restart(void);

/* =========================================================================
 * Veneers NSC: cargador de firmware por BLE
 * ========================================================================= */

/* Estado/progreso del cargador BLE (lo rellena el Seguro; puntero NS validado).*/
typedef struct
{
  uint32_t state;     /* 0=off 1=advert 2=conectado 3=recibiendo 4=prog 5=hecho 6=err */
  uint32_t image;     /* 0=Segura 1=No Segura */
  uint32_t size;      /* tamano anunciado por el host */
  uint32_t received;  /* bytes recibidos */
  uint32_t err;       /* codigo de error */
  uint32_t done_seq;  /* se incrementa al completar una imagen */
} SecureFwuStatus_t;

/* Arranca/detiene el modo cargador BLE (levanta/para la pila BLE). */
void SECURE_FwUpd_Start(void);
void SECURE_FwUpd_Stop(void);

/* Devuelve el estado/progreso del cargador (valida el puntero NS). */
HAL_StatusTypeDef SECURE_FwUpd_GetStatus(SecureFwuStatus_t *st);

#ifdef __cplusplus
}
#endif

#endif /* SECURE_APP_NSC_H */
