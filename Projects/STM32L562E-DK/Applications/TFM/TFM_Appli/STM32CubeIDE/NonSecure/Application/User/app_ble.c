/* =========================================================================
 * @file    app_ble.c
 * @brief   Implementacion del modulo BLE sobre el SPBTLE-RF0 (BlueNRG-MS).
 *
 *          El SPBTLE-RF0 es un "network processor": lleva su propia pila
 *          Bluetooth completa. El STM32 (host) solo dialoga con el por SPI
 *          usando comandos ACI/HCI. Este modulo aporta tres capas:
 *
 *            1. BSP de transporte: init de SPI1 + GPIO (CS/IRQ/RESET) para
 *               los pines de la L562E-DK, el protocolo SPI de BlueNRG-MS
 *               (cabecera de 5 bytes) y la ISR de EXTI6.
 *            2. Arranque de la pila: hci_init -> reset -> GAP/GATT init.
 *            3. Aplicacion: un servicio GATT propio con tres
 *               caracteristicas (mensaje de texto, luz, posicion) y el
 *               arranque del advertising.
 *
 *          Patron no bloqueante (igual que el resto del proyecto):
 *          APP_BLE_Process() vacia la cola de eventos de la pila y debe
 *          llamarse a menudo desde el bucle. Los envios (update_char_value)
 *          son transacciones SPI cortas (~cientos de us).
 *
 *          === API de referencia: BlueNRG-MS de X-CUBE-BLE1 V3.x ===
 *          Si tu version del middleware difiere, los puntos a revisar
 *          estan marcados con "[AJUSTAR SEGUN VERSION]".
 * ========================================================================= */
#include "app_ble.h"
#include "com.h"
#include <stdio.h>
#include <string.h>

/* --- Cabeceras del middleware BlueNRG-MS (X-CUBE-BLE1) ------------------- *
 * Provienen del paquete BlueNRG-MS (Middlewares/ST/BlueNRG-MS). Ver
 * INTEGRACION_BLE.md. Estas son las de la API "clasica" del BlueNRG-MS
 * incluida en STM32CubeL5.                                                 */
#include "hci_tl.h"            /* transporte HCI                            */
#include "hci_tl_interface.h"  /* hci_tl_lowlevel_init / hci_tl_lowlevel_isr */
#include "hci.h"               /* hci_init, hci_user_evt_proc                */
#include "hci_le.h"            /* hci_le_set_scan_resp_data                  */
#include "hci_const.h"
#include "bluenrg_gap.h"       /* tipos y constantes GAP (debe ir antes)     */
#include "bluenrg_aci.h"       /* agrupador de las ACI                       */
#include "bluenrg_hal_aci.h"   /* aci_hal_*                                  */
#include "bluenrg_gap_aci.h"   /* aci_gap_*                                  */
#include "bluenrg_gatt_aci.h"  /* aci_gatt_*                                 */
#include "sm.h"                /* constantes de seguridad / permisos        */
#include "app_gpio.h"          /* PORT_RED, LED_RED (control LED por BLE)   */

/* =========================================================================
 * Constantes
 * ========================================================================= */

/* Nombre que vera el movil en el escaneo (max 7 chars utiles en algunos
 * ejemplos BlueNRG; aqui usamos local name completo en el advertising). */
#define BLE_DEVICE_NAME      'L','5','6','2','-','B','L','E'
#define BLE_DEVICE_NAME_LEN  8U

/* Direccion publica del dispositivo (BD_ADDR). Personalizable. */
#define BLE_BDADDR_0  0xE1
#define BLE_BDADDR_1  0x80
#define BLE_BDADDR_2  0x00
#define BLE_BDADDR_3  0xE1
#define BLE_BDADDR_4  0x80
#define BLE_BDADDR_5  0x02

/* UUIDs de 128 bits del servicio propio, en LITTLE-ENDIAN (como espera la
 * pila). Forma legible (la que vera nRF Connect):
 *   Servicio   : 00000000-0001-11e1-9ab4-0002a5d5c51b
 *   Mensaje    : 00000000-0002-11e1-9ab4-0002a5d5c51b  (Notify, 20 bytes)
 *   Luz (%)    : 00000000-0003-11e1-9ab4-0002a5d5c51b  (Notify+Read, 1 byte)
 *   Posicion   : 00000000-0004-11e1-9ab4-0002a5d5c51b  (Notify+Read, 1 byte)
 * El sufijo 0002a5d5c51b es la base de los ejemplos BlueNRG de ST. */
#define MONITOR_SERVICE_UUID {0x1b,0xc5,0xd5,0xa5,0x02,0x00,0xb4,0x9a,0xe1,0x11,0x01,0x00,0x00,0x00,0x00,0x00}
#define MSG_CHAR_UUID        {0x1b,0xc5,0xd5,0xa5,0x02,0x00,0xb4,0x9a,0xe1,0x11,0x02,0x00,0x00,0x00,0x00,0x00}
#define LIGHT_CHAR_UUID      {0x1b,0xc5,0xd5,0xa5,0x02,0x00,0xb4,0x9a,0xe1,0x11,0x03,0x00,0x00,0x00,0x00,0x00}
#define POS_CHAR_UUID        {0x1b,0xc5,0xd5,0xa5,0x02,0x00,0xb4,0x9a,0xe1,0x11,0x04,0x00,0x00,0x00,0x00,0x00}
/* Caracteristica de comando: el iPhone escribe 1 byte para controlar el LED rojo.
 * Valor 0x01 = LED ON, 0x00 = LED OFF, 0x02 = toggle. */
#define CMD_CHAR_UUID        {0x1b,0xc5,0xd5,0xa5,0x02,0x00,0xb4,0x9a,0xe1,0x11,0x05,0x00,0x00,0x00,0x00,0x00}

/* --- Nordic LED Button Service (LBS) -------------------------------------
 * UUIDs estandar de Nordic que nRF Connect reconoce y muestra con la
 * interfaz grafica "LED and Button State". En little-endian:
 *   Servicio LBS : 00001523-1212-efde-1523-785feabcd123
 *   Button (Notify): 00001524-1212-efde-1523-785feabcd123
 *   LED (Write)    : 00001525-1212-efde-1523-785feabcd123
 * El LED se controla escribiendo 0x01 (ON) / 0x00 (OFF) en la char LED. */
#define LBS_SERVICE_UUID {0x23,0xd1,0xbc,0xea,0x5f,0x78,0x23,0x15,0xde,0xef,0x12,0x12,0x23,0x15,0x00,0x00}
#define LBS_LED_UUID     {0x23,0xd1,0xbc,0xea,0x5f,0x78,0x23,0x15,0xde,0xef,0x12,0x12,0x25,0x15,0x00,0x00}
#define LBS_BUTTON_UUID  {0x23,0xd1,0xbc,0xea,0x5f,0x78,0x23,0x15,0xde,0xef,0x12,0x12,0x24,0x15,0x00,0x00}

/* Velocidad SPI: prescaler 256 (~430 kHz a 110 MHz) para máxima
 * compatibilidad con el BlueNRG-MS durante la depuración */
#define BLE_SPI_PRESCALER    SPI_BAUDRATEPRESCALER_256

/* =========================================================================
 * Variables privadas
 * ========================================================================= */

static SPI_HandleTypeDef hspi1_ble;          /* Handle SPI del transporte    */

/* Handles que devuelve la pila al crear el servicio y sus caracteristicas */
static uint16_t s_serv_handle      = 0U;
static uint16_t s_msg_char_handle  = 0U;
static uint16_t s_light_char_handle= 0U;
static uint16_t s_pos_char_handle  = 0U;
static uint16_t s_cmd_char_handle  = 0U;   /* comando LED desde iPhone */

/* Handles del Nordic LED Button Service */
static uint16_t s_lbs_serv_handle  = 0U;
static uint16_t s_lbs_led_handle   = 0U;
static uint16_t s_lbs_button_handle= 0U;

/* Handle GAP que devuelve aci_gap_init (servicio GAP estandar) */
static uint16_t s_gap_serv_handle  = 0U;
static uint16_t s_dev_name_handle  = 0U;
static uint16_t s_appearance_handle= 0U;

/* Estado de conexion. volatile: lo modifican los callbacks de eventos. */
static volatile uint8_t  s_connected      = 0U;
static volatile uint16_t s_conn_handle    = 0U;
/* Flag para relanzar el advertising tras una desconexion, fuera de la ISR */
static volatile uint8_t  s_set_connectable= 1U;

/* =========================================================================
 * CAPA 1 - Transporte SPI del BlueNRG-MS
 *
 * El BlueNRG-MS usa un protocolo SPI con una cabecera de 5 bytes. Para
 * ESCRIBIR: se baja CS, se envia {0x0A,0,0,0,0} leyendo a la vez 5 bytes
 * de respuesta; si el byte[0] es 0x02 (listo) y hay buffer de escritura
 * suficiente (byte[1]), se envian los datos. Para LEER: igual con
 * {0x0B,0,0,0,0}; si hay datos (byte[3..4] > 0) se leen.
 * ========================================================================= */

/* Espera activa basada en ciclos de CPU (no depende del SysTick).
 * A 110 MHz, ~110000 ciclos = ~1 ms. Usamos un factor conservador. */
/* -------------------------------------------------------------------------
 * BLE_Delay_ms (privada)
 * Retardo en milisegundos robusto frente al contexto TF-M. Si SysTick
 * avanza (HAL_GetTick incrementa), usa espera por tiempo; si detecta que no
 * avanza, recurre a un bucle de ciclos NOP. Evita los cuelgues que daba
 * HAL_Delay cuando el SysTick no estaba operativo en el mundo no seguro.
 * ------------------------------------------------------------------------- */
static void BLE_Delay_ms(uint32_t ms)
{
  uint32_t t0 = HAL_GetTick();
  uint32_t t1 = HAL_GetTick();
  if (t1 != t0 || t1 != 0U)
  {
    HAL_Delay(ms);
  }
  else
  {
    /* SysTick no operativo todavia: bucle de ciclos (~110000 por ms a 110 MHz) */
    volatile uint32_t cycles = ms * 110000UL;
    while (cycles--) { __NOP(); }
  }
}

/* Devuelve 1 si el modulo tiene datos pendientes (linea IRQ a nivel alto). */
/* -------------------------------------------------------------------------
 * BlueNRG_DataPresent (privada)
 * Devuelve 1 si el pin IRQ del modulo (PG6) esta alto, lo que indica que el
 * BlueNRG-MS tiene datos/eventos pendientes de leer; 0 en caso contrario.
 * ------------------------------------------------------------------------- */
static uint8_t BlueNRG_DataPresent(void)
{
  return (HAL_GPIO_ReadPin(BLE_PORT, BLE_IRQ_PIN) == GPIO_PIN_SET) ? 1U : 0U;
}

/* Pulso de reset del modulo (RSTN activo a nivel bajo).
 * Solo genera el pulso; la espera y consumo del boot event se hace
 * en APP_BLE_Init. La IRQ queda deshabilitada al salir. */
/* -------------------------------------------------------------------------
 * BlueNRG_RST (privada)
 * Genera el pulso de reset hardware del modulo (RSTN activo a nivel bajo).
 * Deja la IRQ deshabilitada al salir; la espera y el consumo del evento de
 * arranque (boot event) se hacen despues en APP_BLE_Init.
 * ------------------------------------------------------------------------- */
static void BlueNRG_RST(void)
{
  HAL_NVIC_DisableIRQ(BLE_IRQ_LINE);
  HAL_GPIO_WritePin(BLE_PORT, BLE_RST_PIN, GPIO_PIN_RESET);
  BLE_Delay_ms(5);
  HAL_GPIO_WritePin(BLE_PORT, BLE_RST_PIN, GPIO_PIN_SET);
  BLE_Delay_ms(5);
}

/* Lectura: rellena 'buffer' con hasta 'buff_size' bytes recibidos.
 * Retorna el numero de bytes leidos, o un valor negativo en error. */
/* -------------------------------------------------------------------------
 * BlueNRG_SPI_Read_All (privada)
 * Lee por SPI todos los bytes que el modulo tenga disponibles. Sigue el
 * protocolo del BlueNRG-MS: baja CS, envia la cabecera de lectura
 * {0x0B,...} leyendo 5 bytes de respuesta; si la cabecera indica bytes
 * disponibles (bytes 3-4), los lee a continuacion.
 * @param  buffer     destino de los datos
 * @param  buff_size  tamano maximo del buffer
 * @return numero de bytes leidos (0 si no habia datos)
 * ------------------------------------------------------------------------- */
static int32_t BlueNRG_SPI_Read_All(uint8_t *buffer, uint16_t buff_size)
{
  uint8_t header_master[5] = {0x0B, 0x00, 0x00, 0x00, 0x00};
  uint8_t header_slave[5]  = {0x00};
  uint16_t byte_count;
  int32_t  len = 0;

  HAL_GPIO_WritePin(BLE_PORT, BLE_CS_PIN, GPIO_PIN_RESET);
  /* Delay de setup CS->SCK requerido por el BlueNRG-MS (~1us minimo) */
  for (volatile int d = 0; d < 50; d++) __NOP();
  HAL_SPI_TransmitReceive(&hspi1_ble, header_master, header_slave, 5U, 1000U);

  if (header_slave[0] == 0x02U)
  {
    byte_count = ((uint16_t)header_slave[4] << 8) | header_slave[3];
    if (byte_count > 0U)
    {
      if (byte_count > buff_size) byte_count = buff_size;
      for (uint16_t i = 0U; i < byte_count; i++)
      {
        uint8_t tx = 0xFFU, rx = 0x00U;
        HAL_SPI_TransmitReceive(&hspi1_ble, &tx, &rx, 1U, 1000U);
        buffer[i] = rx;
      }
      len = (int32_t)byte_count;
    }
  }

  HAL_GPIO_WritePin(BLE_PORT, BLE_CS_PIN, GPIO_PIN_SET);
  return len;
}

/* Escritura de hasta dos buffers consecutivos (data1 + data2).
 * Reintenta mientras el modulo no este listo (cabecera != 0x02 o buffer
 * de escritura insuficiente), que es lo normal justo despues de que el
 * modulo respondio a un comando anterior y aun tiene IRQ alto.
 * Retorna 0 si OK, valor negativo si agota los reintentos. */
/* -------------------------------------------------------------------------
 * BlueNRG_SPI_Write (privada)
 * Escribe por SPI uno o dos buffers consecutivos al modulo. CLAVE del
 * proyecto: REINTENTA hasta 1 segundo mientras el modulo no este listo
 * (cabecera != 0x02 o buffer de escritura insuficiente), que es lo normal
 * justo despues de que el modulo respondio a un comando previo y mantiene
 * IRQ alto. En cada reintento sube CS y consume eventos pendientes. Sin
 * estos reintentos, el segundo comando de la secuencia de init nunca se
 * transmitia (era la causa raiz de los fallos de inicializacion).
 * @return 0 si se transmitio, negativo si agoto los reintentos.
 * ------------------------------------------------------------------------- */
static int32_t BlueNRG_SPI_Write(uint8_t *data1, uint8_t *data2,
                                 uint8_t n1, uint8_t n2)
{
  uint8_t header_master[5] = {0x0A, 0x00, 0x00, 0x00, 0x00};
  uint8_t header_slave[5]  = {0x00};
  int32_t result = -1;
  uint32_t timeout = HAL_GetTick() + 1000U;  /* 1 segundo de reintentos */

  while (HAL_GetTick() < timeout)
  {
    header_master[0] = 0x0A;
    header_master[1] = 0x00; header_master[2] = 0x00;
    header_master[3] = 0x00; header_master[4] = 0x00;

    HAL_GPIO_WritePin(BLE_PORT, BLE_CS_PIN, GPIO_PIN_RESET);
    /* Delay de setup CS->SCK requerido por el BlueNRG-MS */
    for (volatile int d = 0; d < 50; d++) __NOP();
    HAL_SPI_TransmitReceive(&hspi1_ble, header_master, header_slave, 5U, 1000U);

    if (header_slave[0] == 0x02U)
    {
      uint8_t wbuf = header_slave[1];   /* bytes libres en buffer de escritura */
      if (wbuf >= (n1 + n2))
      {
        if (n1 > 0U) HAL_SPI_Transmit(&hspi1_ble, data1, n1, 1000U);
        if (n2 > 0U) HAL_SPI_Transmit(&hspi1_ble, data2, n2, 1000U);
        result = 0;
        HAL_GPIO_WritePin(BLE_PORT, BLE_CS_PIN, GPIO_PIN_SET);
        break;                          /* exito: comando transmitido */
      }
    }

    /* Modulo no listo: subir CS y reintentar. Si hay datos pendientes
     * (IRQ alto), los leemos para liberar el modulo. */
    HAL_GPIO_WritePin(BLE_PORT, BLE_CS_PIN, GPIO_PIN_SET);

    if (BlueNRG_DataPresent())
    {
      uint8_t tmp[HCI_READ_PACKET_SIZE];
      hci_notify_asynch_evt(NULL);      /* deja que la pila recoja el evento */
      (void)tmp;
    }
  }

  return result;
}

/* =========================================================================
 * Funciones de bus IO requeridas por tHciIO (hci_tl.h).
 * hci_tl.c las llama a traves de hciContext.io.* para toda comunicacion
 * con el modulo. Adaptamos BlueNRG_SPI_Read_All y BlueNRG_SPI_Write a las
 * firmas que espera la estructura tHciIO.
 * ========================================================================= */

/* Init del bus: el SPI ya esta inicializado en hci_tl_lowlevel_init,
 * asi que esta funcion solo devuelve exito. */
/* HCI_TL_SPI_Init (privada): callback de init del bus que registra la pila.
 * El SPI ya se configura en hci_tl_lowlevel_init, asi que aqui no hace nada. */
static int32_t HCI_TL_SPI_Init(void *pConf)
{
  (void)pConf;
  return 0;
}

/* Reset del modulo: version compatible con el puntero de funcion de tHciIO.
 * No hace nada aqui porque el reset lo gestiona BlueNRG_RST() en APP_BLE_Init
 * despues del registro del bus, con la IRQ deshabilitada. */
/* HCI_TL_SPI_Reset (privada): callback de reset del bus. El reset real lo
 * gestiona BlueNRG_RST() desde APP_BLE_Init, asi que aqui no hace nada. */
static int32_t HCI_TL_SPI_Reset(void)
{
  return 0;
}

/* Recepcion: adapta BlueNRG_SPI_Read_All a la firma de tHciIO.Receive.
 * El parametro size es el maximo del buffer; BlueNRG_SPI_Read_All devuelve
 * los bytes realmente leidos. */
/* HCI_TL_SPI_Receive (privada): adapta BlueNRG_SPI_Read_All a la firma que
 * espera la capa de transporte HCI (tHciIO.Receive). */
static int32_t HCI_TL_SPI_Receive(uint8_t *buffer, uint16_t size)
{
  return BlueNRG_SPI_Read_All(buffer, size);
}

/* Envio: el payload ya llega formateado como:
 *   [0]    = HCI_COMMAND_PKT (0x01)
 *   [1..2] = opcode
 *   [3]    = longitud parametros
 *   [4..n] = parametros
 * BlueNRG_SPI_Write espera (data1, data2, n1, n2). Pasamos el buffer
 * completo como data1 con n1=size y data2/n2 vacios. El cast a uint8_t
 * es seguro porque HCI_MAX_PAYLOAD_SIZE es 128 (< 256). */
/* HCI_TL_SPI_Send (privada): adapta BlueNRG_SPI_Write a la firma que espera
 * la capa de transporte HCI (tHciIO.Send), pasando un solo buffer. */
static int32_t HCI_TL_SPI_Send(uint8_t *buffer, uint16_t size)
{
  uint8_t n = (size > 255U) ? 255U : (uint8_t)size;
  return BlueNRG_SPI_Write(buffer, NULL, n, 0);
}

/* GetTick: devuelve el tick del HAL (usado por hci_send_req para timeouts). */
/* HCI_TL_GetTick (privada): proporciona la base de tiempo (ms) a la pila. */
static int32_t HCI_TL_GetTick(void)
{
  return (int32_t)HAL_GetTick();
}

/* --- Init del bus de bajo nivel (lo invoca la pila en hci_init) ---------- *
 * 1) Configura GPIO y SPI1.                                                  *
 * 2) Registra las funciones de bus en hciContext.io via hci_register_io_bus. *
 * 3) Habilita la IRQ EXTI6 del modulo.                                       */
/* -------------------------------------------------------------------------
 * hci_tl_lowlevel_init
 * La invoca la pila desde hci_init(). Configura el SPI1 y los pines del
 * modulo (SCK, MISO, MOSI, CS, IRQ, RSTN), registra las funciones del bus
 * (init/reset/receive/send/gettick) con hci_register_io_bus, y fija la
 * prioridad de la IRQ del pin IRQ. NO habilita la IRQ aqui: eso se hace en
 * APP_BLE_Init despues de consumir el evento de arranque, para que la ISR
 * no agote el pool de paquetes HCI antes de tiempo.
 * ------------------------------------------------------------------------- */
void hci_tl_lowlevel_init(void)
{
  GPIO_InitTypeDef gpio = {0};

  /* Relojes SPI1, GPIOG y SYSCFG.
   * VddIO2 ya fue habilitado por APP_GPIO_Init (necesario para GPIOG).
   * No lo llamamos aqui para evitar acceder al registro PWR desde NS. */
  __HAL_RCC_GPIOG_CLK_ENABLE();
  __HAL_RCC_SPI1_CLK_ENABLE();
  __HAL_RCC_SYSCFG_CLK_ENABLE();

  gpio.Pin       = BLE_SCK_PIN | BLE_MISO_PIN | BLE_MOSI_PIN;
  gpio.Mode      = GPIO_MODE_AF_PP;
  gpio.Pull      = GPIO_NOPULL;
  gpio.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
  gpio.Alternate = GPIO_AF5_SPI1;
  HAL_GPIO_Init(BLE_PORT, &gpio);

  gpio.Pin   = BLE_CS_PIN;
  gpio.Mode  = GPIO_MODE_OUTPUT_PP;
  gpio.Pull  = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(BLE_PORT, &gpio);
  HAL_GPIO_WritePin(BLE_PORT, BLE_CS_PIN, GPIO_PIN_SET);

  gpio.Pin  = BLE_RST_PIN;
  gpio.Mode = GPIO_MODE_OUTPUT_PP;
  HAL_GPIO_Init(BLE_PORT, &gpio);
  HAL_GPIO_WritePin(BLE_PORT, BLE_RST_PIN, GPIO_PIN_SET);

  gpio.Pin  = BLE_IRQ_PIN;
  gpio.Mode = GPIO_MODE_IT_RISING;
  gpio.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(BLE_PORT, &gpio);

  hspi1_ble.Instance               = SPI1;
  hspi1_ble.Init.Mode              = SPI_MODE_MASTER;
  hspi1_ble.Init.Direction         = SPI_DIRECTION_2LINES;
  hspi1_ble.Init.DataSize          = SPI_DATASIZE_8BIT;
  hspi1_ble.Init.CLKPolarity       = SPI_POLARITY_LOW;
  hspi1_ble.Init.CLKPhase          = SPI_PHASE_1EDGE;
  hspi1_ble.Init.NSS               = SPI_NSS_SOFT;
  hspi1_ble.Init.BaudRatePrescaler = BLE_SPI_PRESCALER;
  hspi1_ble.Init.FirstBit          = SPI_FIRSTBIT_MSB;
  hspi1_ble.Init.TIMode            = SPI_TIMODE_DISABLE;
  hspi1_ble.Init.CRCCalculation    = SPI_CRCCALCULATION_DISABLE;
  hspi1_ble.Init.CRCPolynomial     = 7;
  if (HAL_SPI_Init(&hspi1_ble) != HAL_OK)
  {
    printf("  [BLE] ERROR: fallo init SPI1\r\n");
  }

  /* Registrar el bus IO en la pila: sin este paso hciContext.io.* son NULL
   * y hci_notify_asynch_evt llama a un puntero nulo -> HardFault. */
  tHciIO fops;
  fops.Init    = HCI_TL_SPI_Init;
  fops.DeInit  = NULL;
  fops.Reset   = HCI_TL_SPI_Reset;
  fops.Receive = HCI_TL_SPI_Receive;
  fops.Send    = HCI_TL_SPI_Send;
  fops.DataAck = NULL;
  fops.GetTick = HCI_TL_GetTick;
  hci_register_io_bus(&fops);

  /* Solo configuramos la prioridad aqui. La IRQ se habilitara en APP_BLE_Init
   * despues de consumir el evento de boot, para evitar que la ISR agote el
   * pool de paquetes HCI antes de que los comandos de init puedan usarlo. */
  HAL_NVIC_SetPriority(BLE_IRQ_LINE, 4, 0);
}

/* Implementacion de hci_tl_lowlevel_isr requerida por hci_tl.c (Basic).
 * Se llama desde EXTI6_IRQHandler en cada flanco de subida del pin IRQ.
 * Notifica una vez a la pila; el bucle de la ISR anterior causaba lecturas
 * SPI invalidas que agotaban el pool de paquetes HCI. */
/* -------------------------------------------------------------------------
 * hci_tl_lowlevel_isr
 * Implementacion requerida por hci_tl.c. La llama EXTI6_IRQHandler en cada
 * flanco de subida del pin IRQ. Notifica una sola vez a la pila para que
 * recoja el evento pendiente (mas de una llamada agotaba el pool HCI).
 * ------------------------------------------------------------------------- */
void hci_tl_lowlevel_isr(void)
{
  hci_notify_asynch_evt(NULL);
}

/* ISR de la linea EXTI6 (BLE_INT). Llama a hci_tl_lowlevel_isr (implementada
 * arriba) y limpia el flag del HAL, igual que EXTI13_IRQHandler en app_gpio. */
/* -------------------------------------------------------------------------
 * EXTI6_IRQHandler
 * Vector de interrupcion de la linea EXTI6 (pin IRQ del modulo BLE, PG6).
 * Delega en hci_tl_lowlevel_isr y limpia el flag del HAL.
 * ------------------------------------------------------------------------- */
void EXTI6_IRQHandler(void)
{
  hci_tl_lowlevel_isr();
  HAL_GPIO_EXTI_IRQHandler(BLE_IRQ_PIN);
}

/* hci_cmd_resp_wait: llamada por hci_send_req mientras espera la respuesta.
 * Hacemos polling activo del pin IRQ para no depender del flanco EXTI,
 * que puede no generarse si IRQ ya estaba alto o si llega muy rapido. */
/* -------------------------------------------------------------------------
 * hci_cmd_resp_wait / hci_cmd_resp_release
 * Ganchos que la pila usa al esperar la respuesta a un comando. Aqui hacemos
 * polling activo del pin IRQ para no depender solo del flanco EXTI (que
 * puede no generarse si la IRQ ya estaba alta). release no necesita accion.
 * ------------------------------------------------------------------------- */
void hci_cmd_resp_wait(uint32_t timeout)
{
  uint32_t tickstart = HAL_GetTick();
  while ((HAL_GetTick() - tickstart) < timeout)
  {
    if (BlueNRG_DataPresent())
    {
      hci_notify_asynch_evt(NULL);
    }
    /* Si ya hay paquetes en la cola, hci_send_req los procesara */
  }
}

/* hci_cmd_resp_release: llamada por hci_send_req cuando recibio la respuesta.
 * En modo polling no hay nada que liberar. */
void hci_cmd_resp_release(uint32_t flag)
{
  (void)flag;
}

/* =========================================================================
 * CAPA 3 - Gestion de eventos crudos de la pila
 *
 * En esta version del BlueNRG-MS los eventos asincronos (conexion,
 * desconexion, y ESCRITURAS GATT del movil) se entregan crudos a la
 * funcion registrada en hci_init(). Aqui los parseamos a mano.
 * ========================================================================= */

/* Estructuras de evento HCI (segun bluenrg_def.h / hci_const.h del middleware) */
#define EVT_LE_CONN_COMPLETE      0x01
#define EVT_LE_META_EVENT_CODE    0x3E
#define EVT_DISCONN_COMPLETE      0x05
#define EVT_VENDOR_CODE           0xFF
#define EVT_BLUE_GATT_ATTR_MODIFIED 0x0C01  /* ACI_GATT_ATTRIBUTE_MODIFIED */

/* Procesa una escritura del movil sobre la caracteristica de comando. */
/* -------------------------------------------------------------------------
 * Process_Cmd_Write (privada)
 * Procesa una escritura del movil sobre la caracteristica de comando (0005).
 * Si el handle coincide, interpreta el primer byte: 0x01=LED ON, 0x00=LED
 * OFF, 0x02=toggle, y actua sobre el LED rojo.
 * ------------------------------------------------------------------------- */
static void Process_Cmd_Write(uint16_t attr_handle, uint8_t len, uint8_t *data)
{
  if (len < 1U) return;
  uint8_t cmd = data[0];

  /* Caracteristica de comando propia (0005): 0x01=ON, 0x00=OFF, 0x02=toggle. */
  if (attr_handle == (s_cmd_char_handle + 1U))
  {
    /* OJO logica invertida del LED rojo: RESET=encendido, SET=apagado. */
    if (cmd == 0x01U)
    {
      HAL_GPIO_WritePin(PORT_RED, LED_RED, GPIO_PIN_RESET);  /* encender */
      printf("  [BLE] Comando: LED rojo ON\r\n");
    }
    else if (cmd == 0x00U)
    {
      HAL_GPIO_WritePin(PORT_RED, LED_RED, GPIO_PIN_SET);    /* apagar */
      printf("  [BLE] Comando: LED rojo OFF\r\n");
    }
    else if (cmd == 0x02U)
    {
      HAL_GPIO_TogglePin(PORT_RED, LED_RED);
      printf("  [BLE] Comando: LED rojo TOGGLE\r\n");
    }
  }
  /* Caracteristica LED del Nordic LBS: 0x01=ON, 0x00=OFF (sin toggle).
   * Es la que controla el boton de la interfaz "LED and Button State". */
  else if (attr_handle == (s_lbs_led_handle + 1U))
  {
    if (cmd != 0x00U)
    {
      HAL_GPIO_WritePin(PORT_RED, LED_RED, GPIO_PIN_RESET);  /* encender */
      printf("  [BLE] LBS: LED rojo ON\r\n");
    }
    else
    {
      HAL_GPIO_WritePin(PORT_RED, LED_RED, GPIO_PIN_SET);    /* apagar */
      printf("  [BLE] LBS: LED rojo OFF\r\n");
    }
  }
}

/* Funcion registrada en hci_init: recibe cada paquete de evento HCI crudo.
 * Formato: buffer[0]=tipo(0x04 EVENT), [1]=evt_code, [2]=param_len, [3..]=params */
/* -------------------------------------------------------------------------
 * BLE_Event_CB (privada)
 * Funcion registrada en hci_init: recibe cada paquete de evento HCI crudo y
 * lo parsea. Detecta tres cosas: desconexion (relanza advertising), conexion
 * completada (marca conectado) y, dentro de los eventos vendor-specific, la
 * escritura de atributo GATT (ACI_GATT_ATTRIBUTE_MODIFIED) que dispara el
 * control del LED. Sin registrar este callback, la pila descartaba todos
 * los eventos asincronos (por eso el LED no respondia).
 * @param  pckt  buffer del evento: [0]=tipo [1]=codigo [2]=len [3..]=params
 * ------------------------------------------------------------------------- */
static void BLE_Event_CB(void *pckt)
{
  uint8_t *p = (uint8_t *)pckt;
  uint8_t  evt_code = p[1];
  uint8_t *params   = &p[3];

  if (evt_code == EVT_DISCONN_COMPLETE)
  {
    /* params: status(1) + connection_handle(2) + reason(1) */
    s_connected       = 0U;
    s_set_connectable = 1U;
    printf("\r\n  [BLE] Dispositivo desconectado. Reanudando advertising...\r\n");
  }
  else if (evt_code == EVT_LE_META_EVENT_CODE)
  {
    /* params: subevent(1) + ... */
    if (params[0] == EVT_LE_CONN_COMPLETE)
    {
      /* subevent(1) status(1) conn_handle(2) ... */
      s_conn_handle = (uint16_t)params[2] | ((uint16_t)params[3] << 8);
      s_connected   = 1U;
      printf("\r\n  [BLE] Dispositivo conectado (handle=0x%04X)\r\n", s_conn_handle);
    }
  }
  else if (evt_code == EVT_VENDOR_CODE)
  {
    /* params: ecode_lsb(1) ecode_msb(1) + datos del evento ACI */
    uint16_t ecode = (uint16_t)params[0] | ((uint16_t)params[1] << 8);

    if (ecode == EVT_BLUE_GATT_ATTR_MODIFIED)
    {
      /* Formato BlueNRG-MS IDB05A1 de ACI_GATT_ATTRIBUTE_MODIFIED:
       *   conn_handle(2) attr_handle(2) data_length(1) offset(2) att_data(N)
       * Los datos empiezan tras el ecode (params[0..1]):
       *   params[2..3]=conn_handle, params[4..5]=attr_handle,
       *   params[6]=data_length, params[7..8]=offset, params[9..]=att_data */
      uint16_t attr_handle = (uint16_t)params[4] | ((uint16_t)params[5] << 8);
      uint8_t  data_len    = params[6];
      uint8_t *data        = &params[9];   /* saltar los 2 bytes de offset */
      Process_Cmd_Write(attr_handle, data_len, data);
    }
  }
}

/* =========================================================================
 * CAPA 2/3 - Arranque de la pila y creacion del servicio GATT
 * ========================================================================= */

/* Pone el dispositivo en modo "conectable / descubrible" (advertising). */
/* -------------------------------------------------------------------------
 * Set_Connectable (privada)
 * Arranca el advertising BLE en modo conectable, anunciando el nombre
 * "L562-MON". Es lo que hace visible la placa para que el movil la encuentre
 * y se conecte. Se llama al inicializar y tras cada desconexion.
 * ------------------------------------------------------------------------- */
static void Set_Connectable(void)
{
  uint8_t local_name[1 + BLE_DEVICE_NAME_LEN] =
      { AD_TYPE_COMPLETE_LOCAL_NAME, BLE_DEVICE_NAME };

  /* Parar cualquier advertising previo. Si no habia ninguno, devuelve un
   * codigo de error que aqui es inofensivo (lo ignoramos). Esto evita el
   * error 0x0C (command disallowed) al re-anunciar en una segunda entrada
   * al monitor cuando el modulo seguia en estado discoverable. */
  aci_gap_set_non_discoverable();

  /* Desactivamos cualquier scan response previo */
  hci_le_set_scan_resp_data(0, NULL);

  tBleStatus ret = aci_gap_set_discoverable(
      ADV_IND,                 /* advertising conectable, no dirigido      */
      0x0030, 0x0060,          /* intervalos min/max (~30-60 ms)            */
      PUBLIC_ADDR,
      NO_WHITE_LIST_USE,
      sizeof(local_name), (const char *)local_name,
      0, NULL,                 /* sin lista de UUIDs en el advertising      */
      0, 0);                   /* sin slave conn interval                   */

  if (ret == 0x0CU)
  {
    /* Estado transitorio (command disallowed): el modulo aun no ha salido
     * del modo anterior. Forzamos non_discoverable y reintentamos una vez. */
    aci_gap_set_non_discoverable();
    BLE_Delay_ms(10);
    ret = aci_gap_set_discoverable(
        ADV_IND, 0x0030, 0x0060, PUBLIC_ADDR, NO_WHITE_LIST_USE,
        sizeof(local_name), (const char *)local_name, 0, NULL, 0, 0);
  }

  if (ret != BLE_STATUS_SUCCESS)
  {
    printf("  [BLE] ERROR set_discoverable: 0x%02X\r\n", ret);
  }
  else
  {
    printf("  [BLE] Anunciandose como \"L562-MON\"...\r\n");
  }
}

/* Crea el servicio propio y sus tres caracteristicas. */
/* -------------------------------------------------------------------------
 * Add_Monitor_Service (privada)
 * Crea el servicio GATT propio (UUID ...0001) y sus cinco caracteristicas:
 *   0002 mensaje texto (Notify), 0003 luz (Read+Notify), 0004 posicion
 *   (Read+Notify) y 0005 comando LED (Write Without Response). Guarda los
 *   handles que devuelve la pila para usarlos al notificar/actualizar.
 * @return HAL_OK si se crearon todos, HAL_ERROR si fallo alguno.
 * ------------------------------------------------------------------------- */
static HAL_StatusTypeDef Add_Monitor_Service(void)
{
  const uint8_t serv_uuid[16]  = MONITOR_SERVICE_UUID;
  const uint8_t msg_uuid[16]   = MSG_CHAR_UUID;
  const uint8_t light_uuid[16] = LIGHT_CHAR_UUID;
  const uint8_t pos_uuid[16]   = POS_CHAR_UUID;
  const uint8_t cmd_uuid[16]   = CMD_CHAR_UUID;
  const uint8_t lbs_serv[16]   = LBS_SERVICE_UUID;
  const uint8_t lbs_led[16]    = LBS_LED_UUID;
  const uint8_t lbs_btn[16]    = LBS_BUTTON_UUID;
  /* UUID del descriptor estandar "Characteristic User Description" (0x2901),
   * que nRF Connect muestra como nombre legible debajo de cada caracteristica. */
  const uint8_t desc_uuid[2]   = {0x01, 0x29};
  uint16_t desc_handle;
  tBleStatus ret;

  /* ----- Servicio propio del monitor (UUID ...0001) -----
   * Reservamos 20 attribute records: 1 servicio + caracteristicas + sus
   * descriptores de nombre (cada descriptor consume un record extra). */
  ret = aci_gatt_add_serv(UUID_TYPE_128, serv_uuid,
                          PRIMARY_SERVICE, 20, &s_serv_handle);
  if (ret != BLE_STATUS_SUCCESS) goto fail;

  /* Caracteristica 0002: mensaje texto, solo NOTIFY. */
  ret = aci_gatt_add_char(s_serv_handle, UUID_TYPE_128, msg_uuid,
                          BLE_MSG_MAX_LEN, CHAR_PROP_NOTIFY,
                          ATTR_PERMISSION_NONE, GATT_DONT_NOTIFY_EVENTS,
                          16, 1, &s_msg_char_handle);
  if (ret != BLE_STATUS_SUCCESS) goto fail;
  /* Nombre legible para esta caracteristica. */
  aci_gatt_add_char_desc(s_serv_handle, s_msg_char_handle,
                         UUID_TYPE_16, desc_uuid,
                         16, 7, (const void *)"Mensaje",
                         ATTR_PERMISSION_NONE, ATTR_ACCESS_READ_ONLY,
                         GATT_DONT_NOTIFY_EVENTS, 16, 0, &desc_handle);

  /* Caracteristica 0003: nivel de luz (0-100), READ + NOTIFY. */
  ret = aci_gatt_add_char(s_serv_handle, UUID_TYPE_128, light_uuid,
                          1, CHAR_PROP_READ | CHAR_PROP_NOTIFY,
                          ATTR_PERMISSION_NONE, GATT_DONT_NOTIFY_EVENTS,
                          16, 0, &s_light_char_handle);
  if (ret != BLE_STATUS_SUCCESS) goto fail;
  aci_gatt_add_char_desc(s_serv_handle, s_light_char_handle,
                         UUID_TYPE_16, desc_uuid,
                         16, 13, (const void *)"Nivel de luz",
                         ATTR_PERMISSION_NONE, ATTR_ACCESS_READ_ONLY,
                         GATT_DONT_NOTIFY_EVENTS, 16, 0, &desc_handle);

  /* Caracteristica 0004: posicion (1=horiz, 2=vert, 3=inclinada). */
  ret = aci_gatt_add_char(s_serv_handle, UUID_TYPE_128, pos_uuid,
                          1, CHAR_PROP_READ | CHAR_PROP_NOTIFY,
                          ATTR_PERMISSION_NONE, GATT_DONT_NOTIFY_EVENTS,
                          16, 0, &s_pos_char_handle);
  if (ret != BLE_STATUS_SUCCESS) goto fail;
  aci_gatt_add_char_desc(s_serv_handle, s_pos_char_handle,
                         UUID_TYPE_16, desc_uuid,
                         16, 8, (const void *)"Posicion",
                         ATTR_PERMISSION_NONE, ATTR_ACCESS_READ_ONLY,
                         GATT_DONT_NOTIFY_EVENTS, 16, 0, &desc_handle);

  /* Caracteristica 0005: comando LED (Write Without Response).
   *   0x01=ON, 0x00=OFF, 0x02=toggle. GATT_NOTIFY_ATTRIBUTE_WRITE hace que
   *   la pila entregue la escritura a BLE_Event_CB. */
  ret = aci_gatt_add_char(s_serv_handle, UUID_TYPE_128, cmd_uuid,
                          1, CHAR_PROP_WRITE_WITHOUT_RESP,
                          ATTR_PERMISSION_NONE, GATT_NOTIFY_ATTRIBUTE_WRITE,
                          16, 0, &s_cmd_char_handle);
  if (ret != BLE_STATUS_SUCCESS) goto fail;
  aci_gatt_add_char_desc(s_serv_handle, s_cmd_char_handle,
                         UUID_TYPE_16, desc_uuid,
                         16, 10, (const void *)"Comando LED",
                         ATTR_PERMISSION_NONE, ATTR_ACCESS_READ_ONLY,
                         GATT_DONT_NOTIFY_EVENTS, 16, 0, &desc_handle);

  /* ----- Nordic LED Button Service (LBS) -----
   * nRF Connect lo reconoce y muestra la interfaz "LED and Button State".
   * Reservamos 9 records: 1 servicio + 2 caracteristicas con sus extras. */
  ret = aci_gatt_add_serv(UUID_TYPE_128, lbs_serv,
                          PRIMARY_SERVICE, 9, &s_lbs_serv_handle);
  if (ret != BLE_STATUS_SUCCESS) goto fail;

  /* Caracteristica LED (Write y Write Without Response): el movil escribe
   *   0x01=ON, 0x00=OFF. Tambien la enlazamos al control del LED rojo. */
  ret = aci_gatt_add_char(s_lbs_serv_handle, UUID_TYPE_128, lbs_led,
                          1, CHAR_PROP_WRITE | CHAR_PROP_WRITE_WITHOUT_RESP,
                          ATTR_PERMISSION_NONE, GATT_NOTIFY_ATTRIBUTE_WRITE,
                          16, 0, &s_lbs_led_handle);
  if (ret != BLE_STATUS_SUCCESS) goto fail;

  /* Caracteristica Button (Read + Notify): estado del boton USER. */
  ret = aci_gatt_add_char(s_lbs_serv_handle, UUID_TYPE_128, lbs_btn,
                          1, CHAR_PROP_READ | CHAR_PROP_NOTIFY,
                          ATTR_PERMISSION_NONE, GATT_DONT_NOTIFY_EVENTS,
                          16, 0, &s_lbs_button_handle);
  if (ret != BLE_STATUS_SUCCESS) goto fail;

  printf("  [BLE] Servicio monitor creado (serv=0x%04X)\r\n", s_serv_handle);
  printf("  [BLE] Servicio LBS creado (serv=0x%04X)\r\n", s_lbs_serv_handle);
  return HAL_OK;

fail:
  printf("  [BLE] ERROR creando servicio/caracteristica: 0x%02X\r\n", ret);
  return HAL_ERROR;
}

/* =========================================================================
 * Implementacion publica
 * ========================================================================= */

/* -------------------------------------------------------------------------
 * APP_BLE_Init
 * Arranca la pila BLE completa y deja la placa anunciandose. Secuencia:
 *   1. hci_init (registra el callback de eventos y el bus SPI).
 *   2. Reset del modulo y consumo del evento de arranque por polling.
 *   3. Habilita la IRQ y envia la secuencia de configuracion: direccion
 *      publica, gatt_init, gap_init, nombre, potencia TX.
 *   4. Crea el servicio propio (Add_Monitor_Service) y arranca el
 *      advertising (Set_Connectable).
 * @return HAL_OK si toda la inicializacion fue correcta, HAL_ERROR si fallo.
 * ------------------------------------------------------------------------- */
HAL_StatusTypeDef APP_BLE_Init(void)
{
  uint8_t bdaddr[6] = { BLE_BDADDR_0, BLE_BDADDR_1, BLE_BDADDR_2,
                        BLE_BDADDR_3, BLE_BDADDR_4, BLE_BDADDR_5 };
  uint8_t dev_name[BLE_DEVICE_NAME_LEN] = { BLE_DEVICE_NAME };
  tBleStatus ret;

  printf("\r\n  [BLE] Inicializando modulo SPBTLE-RF0...\r\n");

  hci_init(BLE_Event_CB, NULL);

  BlueNRG_RST();

  /* CRITICO: el modulo envia su evento de boot (04 FF 03 01 00 01) unos
   * milisegundos DESPUES de salir del reset. Hay que consumirlo ANTES de
   * enviar cualquier comando, o el primer comando se pierde y da timeout.
   * Esperamos activamente a que llegue ese evento (IRQ alto) y lo leemos.   */
  {
    uint32_t t = HAL_GetTick() + 500U;
    uint8_t boot_buf[8];
    int32_t n;

    /* Esperar a que el modulo levante IRQ con el boot event */
    while (BlueNRG_DataPresent() == 0U && HAL_GetTick() < t) { /* espera */ }

    /* Leer y descartar todo lo que el modulo tenga pendiente (boot event) */
    while (BlueNRG_DataPresent())
    {
      n = BlueNRG_SPI_Read_All(boot_buf, sizeof(boot_buf));
      (void)n;
      /* pequena espera para que el modulo baje IRQ */
      BLE_Delay_ms(5);
    }
  }

  /* Ahora el modulo esta listo y sin eventos pendientes. Habilitamos IRQ. */
  __HAL_GPIO_EXTI_CLEAR_IT(BLE_IRQ_PIN);
  HAL_NVIC_EnableIRQ(BLE_IRQ_LINE);

  ret = aci_hal_write_config_data(CONFIG_DATA_PUBADDR_OFFSET,
                                  CONFIG_DATA_PUBADDR_LEN, bdaddr);
  if (ret != BLE_STATUS_SUCCESS)
  {
    printf("  [BLE] ERROR write_config_data BD_ADDR: 0x%02X\r\n", ret);
    return HAL_ERROR;
  }

  /* 5) Inicializar GATT y GAP en rol periferico. */
  ret = aci_gatt_init();
  if (ret != BLE_STATUS_SUCCESS)
  {
    printf("  [BLE] ERROR gatt_init: 0x%02X\r\n", ret);
    return HAL_ERROR;
  }

  /* Pequena espera tras gatt_init: reconfigura la base de datos de atributos
   * internamente y gap_init necesita que haya terminado. */
  BLE_Delay_ms(20);

  /* Vaciar cualquier evento pendiente del modulo (IRQ alto) antes de gap_init,
   * para que no interfiera con la recepcion de la respuesta. */
  {
    uint8_t tmp[8];
    while (BlueNRG_DataPresent())
    {
      BlueNRG_SPI_Read_All(tmp, sizeof(tmp));
      BLE_Delay_ms(2);
    }
  }

  /* aci_gap_init para BlueNRG-MS: formato de 3 parametros (role, privacy,
   * device_name_char_len). Opcode 0xFC8A confirmado en UM1865.
   * device_name_char_len debe ser >= longitud del nombre que pondremos. */
  ret = aci_gap_init_IDB05A1(0x01 /* GAP_PERIPHERAL_ROLE */,
                             0x00 /* privacy disabled */,
                             0x08 /* device_name_char_len */,
                             &s_gap_serv_handle, &s_dev_name_handle,
                             &s_appearance_handle);
  if (ret != BLE_STATUS_SUCCESS)
  {
    printf("  [BLE] ERROR gap_init: 0x%02X\r\n", ret);
    return HAL_ERROR;
  }

  /* 6) Escribir el nombre del dispositivo en la caracteristica GAP. */
  aci_gatt_update_char_value(s_gap_serv_handle, s_dev_name_handle,
                             0, BLE_DEVICE_NAME_LEN, dev_name);

  /* 7) Potencia de transmision (nivel alto, 4 dBm en BlueNRG-MS). */
  aci_hal_set_tx_power_level(1, 4);

  /* 8) Crear nuestro servicio de monitor. */
  if (Add_Monitor_Service() != HAL_OK)
  {
    return HAL_ERROR;
  }

  /* 9) Arrancar el advertising. */
  Set_Connectable();
  s_set_connectable = 0U;

  printf("  [BLE] Listo. Anunciando como \"L562-MON\".\r\n");
  printf("  [BLE] Conectate con nRF Connect o ST BLE Toolbox.\r\n\n");
  return HAL_OK;
}

/* -------------------------------------------------------------------------
 * APP_BLE_Process
 * Debe llamarse periodicamente desde el bucle principal y el del monitor.
 * Vacia la cola de eventos de la pila (lo que dispara los callbacks de
 * conexion/desconexion/escritura) y relanza el advertising si hubo una
 * desconexion. Si la pila no se inicializo, no hace nada.
 * ------------------------------------------------------------------------- */
void APP_BLE_Process(void)
{
  /* Si la pila no se inicializo correctamente (servicio no creado),
   * no hacemos nada para no bloquear el resto de la aplicacion. */
  if (s_serv_handle == 0U) return;

  /* Polling activo del pin IRQ: si el modulo tiene datos pendientes (p.ej.
   * una escritura del movil al LED), los recogemos ya sin esperar al flanco
   * de subida de EXTI Vaciamos TODOS los eventos pendientes en un bucle acotado
   * para no bloquear si el modulo mantuviera IRQ alto de forma anomala. */
  {
    uint8_t guard = 0U;
    while (BlueNRG_DataPresent() && (guard++ < 8U))
    {
      hci_notify_asynch_evt(NULL);
    }
  }

  /* Vacia la cola de eventos de la pila (conexion, desconexion, escrituras),
   * lo que dispara los callbacks correspondientes (BLE_Event_CB). */
  hci_user_evt_proc();

  /* Si nos hemos quedado sin conexion, relanzamos el advertising fuera
   * del contexto de interrupcion. */
  if (s_set_connectable)
  {
    Set_Connectable();
    s_set_connectable = 0U;
  }
}

/* -------------------------------------------------------------------------
 * APP_BLE_SendMessage
 * Envia una cadena de texto al movil por la caracteristica 0002 (Notify).
 * La cadena se trunca a BLE_MSG_MAX_LEN bytes si es mas larga.
 * @param  msg  cadena ASCII terminada en '\0'
 * ------------------------------------------------------------------------- */
void APP_BLE_SendMessage(const char *msg)
{
  if (msg == NULL) return;

  uint8_t len = (uint8_t)strlen(msg);
  if (len > BLE_MSG_MAX_LEN)
  {
    len = BLE_MSG_MAX_LEN;
  }

  /* Actualiza el valor del atributo. Si hay cliente suscrito a NOTIFY,
   * la pila emite la notificacion automaticamente. Si no hay nadie,
   * solo se guarda el valor (un cliente que lea despues lo vera). */
  aci_gatt_update_char_value(s_serv_handle, s_msg_char_handle,
                             0, len, (uint8_t *)msg);
}

/* -------------------------------------------------------------------------
 * APP_BLE_UpdateLight
 * Actualiza el valor (1 byte, 0-100) de la caracteristica 0003. Si hay un
 * cliente suscrito, la pila envia la notificacion automaticamente.
 * ------------------------------------------------------------------------- */
void APP_BLE_UpdateLight(uint32_t light_pct)
{
  uint8_t v = (light_pct > 100U) ? 100U : (uint8_t)light_pct;
  aci_gatt_update_char_value(s_serv_handle, s_light_char_handle, 0, 1, &v);
}

/* -------------------------------------------------------------------------
 * APP_BLE_UpdatePosition
 * Actualiza el valor (1 byte: 1=horiz, 2=vert, 3=inclinada) de la
 * caracteristica 0004, notificando al cliente suscrito.
 * ------------------------------------------------------------------------- */
void APP_BLE_UpdatePosition(uint8_t pos_code)
{
  aci_gatt_update_char_value(s_serv_handle, s_pos_char_handle, 0, 1, &pos_code);
}

/* -------------------------------------------------------------------------
 * APP_BLE_IsConnected
 * Devuelve 1 si hay un dispositivo conectado actualmente, 0 si no.
 * ------------------------------------------------------------------------- */
uint8_t APP_BLE_IsConnected(void)
{
  return s_connected;
}

/* -------------------------------------------------------------------------
 * APP_BLE_Stop
 * Detiene la actividad BLE al salir del modo monitor: si hay un dispositivo
 * conectado lo desconecta, y para el advertising para que la placa deje de
 * ser visible/conectable. La pila queda inicializada, asi que al volver a
 * entrar al monitor basta con relanzar el advertising.
 * ------------------------------------------------------------------------- */
void APP_BLE_Stop(void)
{
  if (s_serv_handle == 0U) return;   /* nunca se inicializo */

  /* Si hay conexion activa, cerrarla. */
  if (s_connected)
  {
    aci_gap_terminate(s_conn_handle, 0x13 /* remote user terminated */);
    s_connected = 0U;
  }

  /* Parar el advertising (modo no detectable). */
  aci_gap_set_non_discoverable();

  /* No volver a relanzar advertising automaticamente hasta que se pida. */
  s_set_connectable = 0U;
}

/* -------------------------------------------------------------------------
 * APP_BLE_Restart
 * Vuelve a poner la placa en modo conectable (advertising) sin reinicializar
 * la pila. Se usa al reentrar al modo monitor cuando el BLE ya se arranco
 * una vez.
 * ------------------------------------------------------------------------- */
void APP_BLE_Restart(void)
{
  if (s_serv_handle == 0U) return;
  Set_Connectable();
  /* Limpiar el flag para que APP_BLE_Process no vuelva a llamar a
   * Set_Connectable inmediatamente (daria BLE_STATUS_COMMAND_DISALLOWED
   * 0x0C porque el advertising ya esta activo). */
  s_set_connectable = 0U;
}
