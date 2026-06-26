/* =========================================================================
 * @file    app_ble.h
 * @brief   Interfaz publica del modulo BLE (modulo SPBTLE-RF0 / BlueNRG-MS).
 *
 *          Permite anunciar la placa por Bluetooth Low Energy y enviar los
 *          mensajes de estado del modo monitor (luz, posicion, media ADC)
 *          a un movil mediante un servicio GATT propio.
 *
 *          Se visualiza con la app "ST BLE Toolbox" (Android/iOS): basta
 *          conectarse al dispositivo "L562-MON", abrir el servicio
 *          0x...0001 y activar las notificaciones de la caracteristica
 *          de mensajes (0x...0002) para ver el texto en ASCII.
 *
 *          HARDWARE (STM32L562E-DK, tabla 23 del UM2617):
 *            PG2 -> SPI1_SCK     PG5 -> BLE_CS  (GPIO salida, software)
 *            PG3 -> SPI1_MISO    PG6 -> BLE_INT (EXTI6, IRQ del modulo)
 *            PG4 -> SPI1_MOSI    PG8 -> BLE_RSTN(GPIO salida, reset)
 *
 *          NOTA TrustZone (igual que EXTI13 en app_gpio): para que el
 *          NVIC atienda la IRQ del BLE (EXTI6) la linea debe estar
 *          asignada al mundo no seguro en target_cfg.c. Ademas SPI1 y
 *          GPIOG deben configurarse como NO seguros (GPIO_NSEC / SPI1
 *          en TZSC). Ver INTEGRACION_BLE.md.
 *
 *          DEPENDENCIA: requiere el middleware X-CUBE-BLE1 (pila de host
 *          BlueNRG-MS, V3.x). Ver INTEGRACION_BLE.md para anadirlo.
 * ========================================================================= */
#ifndef APP_BLE_H
#define APP_BLE_H

#include "stm32l5xx_hal.h"
#include <stdint.h>

/* --- Definiciones de hardware (pines del modulo BLE en la L562E-DK) ----- */
#define BLE_PORT            GPIOG

#define BLE_SCK_PIN         GPIO_PIN_2    /* PG2 -> SPI1_SCK              */
#define BLE_MISO_PIN        GPIO_PIN_3    /* PG3 -> SPI1_MISO            */
#define BLE_MOSI_PIN        GPIO_PIN_4    /* PG4 -> SPI1_MOSI            */
#define BLE_CS_PIN          GPIO_PIN_5    /* PG5 -> chip select (GPIO)   */
#define BLE_IRQ_PIN         GPIO_PIN_6    /* PG6 -> BLE_INT (EXTI6)      */
#define BLE_RST_PIN         GPIO_PIN_8    /* PG8 -> BLE_RSTN (reset)     */

#define BLE_IRQ_LINE        EXTI6_IRQn    /* Una IRQ por linea en L5     */

/* Longitud maxima del payload de una notificacion con MTU por defecto
 * (ATT_MTU = 23 -> 23 - 3 = 20 bytes utiles). Los mensajes mas largos
 * se truncan a este tamano antes de enviarse. */
#define BLE_MSG_MAX_LEN     20U

/* --- Funciones publicas -------------------------------------------------- */

/**
 * @brief  Inicializa el modulo BLE completo:
 *         SPI1 + GPIO (CS/IRQ/RESET) -> pila BlueNRG-MS -> GAP/GATT ->
 *         servicio propio -> arranque del advertising.
 * @note   Debe llamarse una sola vez desde main() despues de HAL_Init()
 *         y de APP_GPIO_Init() (que ya habilita VddIO2 para GPIOG).
 * @retval HAL_OK si el modulo arranco y esta anunciandose.
 */
HAL_StatusTypeDef APP_BLE_Init(void);

/**
 * @brief  Procesa los eventos pendientes de la pila BLE.
 * @note   Debe llamarse de forma periodica y frecuente desde el bucle
 *         principal / bucle del monitor (es no bloqueante). Gestiona
 *         conexion, desconexion y reinicio del advertising.
 */
void APP_BLE_Process(void);

/**
 * @brief  Envia un mensaje de texto por la caracteristica de mensajes.
 *         Actualiza el valor del atributo y, si hay un cliente suscrito,
 *         emite la notificacion. Si nadie esta conectado, solo actualiza
 *         el valor local (no bloquea ni falla).
 * @param  msg  Cadena ASCII terminada en '\0'. Se trunca a BLE_MSG_MAX_LEN.
 */
void APP_BLE_SendMessage(const char *msg);

/**
 * @brief  Actualiza la caracteristica de iluminacion (0-100 %).
 * @param  light_pct  Porcentaje de iluminacion (se satura a 100).
 */
void APP_BLE_UpdateLight(uint32_t light_pct);

/**
 * @brief  Actualiza la caracteristica de posicion.
 * @param  pos_code  0=desconocida, 1=horizontal, 2=vertical, 3=inclinada.
 */
void APP_BLE_UpdatePosition(uint8_t pos_code);

/**
 * @brief  Indica si hay un cliente (movil) conectado actualmente.
 * @retval 1 si hay conexion activa, 0 en caso contrario.
 */
uint8_t APP_BLE_IsConnected(void);

/**
 * @brief  Detiene la actividad BLE: desconecta y para el advertising.
 *         Se llama al salir del modo monitor. La pila queda inicializada.
 */
void APP_BLE_Stop(void);

/**
 * @brief  Relanza el advertising sin reinicializar la pila (reentrada al
 *         modo monitor cuando el BLE ya se arranco una vez).
 */
void APP_BLE_Restart(void);

#endif /* APP_BLE_H */
