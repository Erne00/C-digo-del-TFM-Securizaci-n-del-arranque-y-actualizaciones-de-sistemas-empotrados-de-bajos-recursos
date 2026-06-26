/* =========================================================================
 * @file    secure_ble.c
 * @brief   Modulo BLE (SPBTLE-RF0 / BlueNRG-MS) en el Mundo Seguro.
 *
 *          Portado desde NonSecure/.../app_ble.c. Cambios:
 *            - Se ejecuta en el Mundo Seguro: SPI1 marcado SEC, pines
 *              PG2-PG6/PG8 con SECCFGR seguro, EXTI6 e IRQ EXTI6_IRQn en
 *              estado seguro (atendida en el vector seguro).
 *            - SIN printf (el UART es no seguro): se eliminaron las trazas.
 *            - El LED rojo (PD3) se controla desde aqui (control BLE del LED)
 *              usando los macros de secure_button.h; el pin es seguro.
 *
 *          La pila BlueNRG-MS (Middlewares/ST/BlueNRG-MS) debe compilarse en
 *          el build Seguro (hci/, utils/). Ver el plan de migracion.
 *
 *          === API de referencia: BlueNRG-MS de X-CUBE-BLE1 V3.x ===
 * ========================================================================= */
#include "secure_ble.h"
#include "secure_button.h"     /* PORT_RED, LED_RED (control LED por BLE)    */
#include "secure_ospi.h"       /* programacion de los slots secundarios OSPI */
#include <string.h>

/* --- Slots secundarios en la flash OSPI (offsets dentro del chip) --- */
#define FWU_AREA2_OFF    0x100000UL   /* imagen Segura  (slot secundario)      */
#define FWU_AREA2_SIZE   0x028000UL   /* = FLASH_S_PARTITION_SIZE              */
#define FWU_AREA3_OFF    0x128000UL   /* imagen No Segura (slot secundario)    */
#define FWU_AREA3_SIZE   0x100000UL   /* = FLASH_NS_PARTITION_SIZE             */
#define FWU_SECTOR       0x1000UL     /* subsector 4 KB                        */

/* Magic trailer de MCUboot (identico al que escribe el Loader) para que
 * MCUboot instale la imagen del slot secundario en el proximo reinicio. */
static const uint32_t FWU_MAGIC_TRAILER[4] =
  { 0xf395c277UL, 0x7fefd260UL, 0x0f505235UL, 0x8079b62cUL };

/* --- Cabeceras del middleware BlueNRG-MS (X-CUBE-BLE1) ------------------- */
#include "hci_tl.h"
#include "hci_tl_interface.h"
#include "hci.h"
#include "hci_le.h"
#include "hci_const.h"
#include "bluenrg_gap.h"
#include "bluenrg_aci.h"
#include "bluenrg_hal_aci.h"
#include "bluenrg_gap_aci.h"
#include "bluenrg_gatt_aci.h"
#include "sm.h"

/* =========================================================================
 * Constantes
 * ========================================================================= */
#define BLE_DEVICE_NAME      'L','5','6','2','-','B','L','E'
#define BLE_DEVICE_NAME_LEN  8U

#define BLE_BDADDR_0  0xE1
#define BLE_BDADDR_1  0x80
#define BLE_BDADDR_2  0x00
#define BLE_BDADDR_3  0xE1
#define BLE_BDADDR_4  0x80
#define BLE_BDADDR_5  0x02

#define MONITOR_SERVICE_UUID {0x1b,0xc5,0xd5,0xa5,0x02,0x00,0xb4,0x9a,0xe1,0x11,0x01,0x00,0x00,0x00,0x00,0x00}
#define MSG_CHAR_UUID        {0x1b,0xc5,0xd5,0xa5,0x02,0x00,0xb4,0x9a,0xe1,0x11,0x02,0x00,0x00,0x00,0x00,0x00}
#define LIGHT_CHAR_UUID      {0x1b,0xc5,0xd5,0xa5,0x02,0x00,0xb4,0x9a,0xe1,0x11,0x03,0x00,0x00,0x00,0x00,0x00}
#define POS_CHAR_UUID        {0x1b,0xc5,0xd5,0xa5,0x02,0x00,0xb4,0x9a,0xe1,0x11,0x04,0x00,0x00,0x00,0x00,0x00}
#define CMD_CHAR_UUID        {0x1b,0xc5,0xd5,0xa5,0x02,0x00,0xb4,0x9a,0xe1,0x11,0x05,0x00,0x00,0x00,0x00,0x00}

#define LBS_SERVICE_UUID {0x23,0xd1,0xbc,0xea,0x5f,0x78,0x23,0x15,0xde,0xef,0x12,0x12,0x23,0x15,0x00,0x00}
#define LBS_LED_UUID     {0x23,0xd1,0xbc,0xea,0x5f,0x78,0x23,0x15,0xde,0xef,0x12,0x12,0x25,0x15,0x00,0x00}
#define LBS_BUTTON_UUID  {0x23,0xd1,0xbc,0xea,0x5f,0x78,0x23,0x15,0xde,0xef,0x12,0x12,0x24,0x15,0x00,0x00}

/* --- Servicio de actualizacion de firmware por BLE (cargador) ---
 * CTRL : el host escribe comandos (START / FINISH / ABORT).
 * DATA : el host escribe los trozos del binario (Write-With-Response = fiable).
 * STAT : Read/Notify con el estado y el progreso (lo lee/recibe el host).   */
#define FWU_SERVICE_UUID {0x1b,0xc5,0xd5,0xa5,0x02,0x00,0xb4,0x9a,0xe1,0x11,0x10,0x00,0x00,0x00,0x00,0x00}
#define FWU_CTRL_UUID    {0x1b,0xc5,0xd5,0xa5,0x02,0x00,0xb4,0x9a,0xe1,0x11,0x11,0x00,0x00,0x00,0x00,0x00}
#define FWU_DATA_UUID    {0x1b,0xc5,0xd5,0xa5,0x02,0x00,0xb4,0x9a,0xe1,0x11,0x12,0x00,0x00,0x00,0x00,0x00}
#define FWU_STAT_UUID    {0x1b,0xc5,0xd5,0xa5,0x02,0x00,0xb4,0x9a,0xe1,0x11,0x13,0x00,0x00,0x00,0x00,0x00}

/* Comandos del host por la caracteristica CTRL. */
#define FWU_CMD_START    0x01U   /* [0x01][image_id][size LE 32b]              */
#define FWU_CMD_FINISH   0x02U   /* [0x02]                                     */
#define FWU_CMD_ABORT    0x03U   /* [0x03]                                     */

/* Carga util maxima por trozo de DATA (MTU ATT 23 -> 20 bytes utiles). */
#define FWU_DATA_MAX     20U

#define BLE_SPI_PRESCALER    SPI_BAUDRATEPRESCALER_256

/* =========================================================================
 * Variables privadas (RAM segura)
 * ========================================================================= */
static SPI_HandleTypeDef hspi1_ble;

static uint16_t s_serv_handle      = 0U;
static uint16_t s_msg_char_handle  = 0U;
static uint16_t s_light_char_handle= 0U;
static uint16_t s_pos_char_handle  = 0U;
static uint16_t s_cmd_char_handle  = 0U;

static uint16_t s_lbs_serv_handle  = 0U;
static uint16_t s_lbs_led_handle   = 0U;
static uint16_t s_lbs_button_handle= 0U;

static uint16_t s_gap_serv_handle  = 0U;
static uint16_t s_dev_name_handle  = 0U;
static uint16_t s_appearance_handle= 0U;

static volatile uint8_t  s_connected      = 0U;
static volatile uint16_t s_conn_handle    = 0U;
static volatile uint8_t  s_set_connectable= 1U;

/* --- Servicio de actualizacion de firmware por BLE --- */
static uint16_t s_fwu_serv_handle = 0U;
static uint16_t s_fwu_ctrl_handle = 0U;
static uint16_t s_fwu_data_handle = 0U;
static uint16_t s_fwu_stat_handle = 0U;

/* Estado del cargador BLE (lo exponen los veneers SECURE_FwUpd_*).
 * 0=idle 1=advert 2=conectado/listo 3=recibiendo 4=programando 5=hecho 6=error */
static volatile uint8_t  s_fwu_state    = 0U;
static volatile uint8_t  s_fwu_image    = 0U;   /* 0=Segura 1=No Segura          */
static volatile uint32_t s_fwu_size     = 0U;   /* tamano anunciado por el host  */
static volatile uint32_t s_fwu_received = 0U;   /* bytes recibidos               */
static volatile uint8_t  s_fwu_err      = 0U;   /* codigo de error               */
static volatile uint8_t  s_fwu_finished = 0U;   /* 1 = FINISH recibido y validado*/
static uint32_t s_fwu_base      = 0U;   /* offset OSPI del slot destino          */
static uint32_t s_fwu_slot_size = 0U;   /* tamano del slot destino               */
static uint32_t s_fwu_erase_ptr = 0U;   /* siguiente offset a borrar (perezoso)  */
static volatile uint8_t  s_fwu_mode     = 0U;   /* 1 = modo cargador activo       */
static volatile uint32_t s_fwu_done_seq = 0U;   /* se incrementa al completar      */

/* =========================================================================
 * CAPA 1 - Transporte SPI del BlueNRG-MS
 * ========================================================================= */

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
    volatile uint32_t cycles = ms * 110000UL;
    while (cycles--) { __NOP(); }
  }
}

static uint8_t BlueNRG_DataPresent(void)
{
  return (HAL_GPIO_ReadPin(BLE_PORT, BLE_IRQ_PIN) == GPIO_PIN_SET) ? 1U : 0U;
}

static void BlueNRG_RST(void)
{
  HAL_NVIC_DisableIRQ(BLE_IRQ_LINE);
  HAL_GPIO_WritePin(BLE_PORT, BLE_RST_PIN, GPIO_PIN_RESET);
  BLE_Delay_ms(5);
  HAL_GPIO_WritePin(BLE_PORT, BLE_RST_PIN, GPIO_PIN_SET);
  BLE_Delay_ms(5);
}

static int32_t BlueNRG_SPI_Read_All(uint8_t *buffer, uint16_t buff_size)
{
  uint8_t header_master[5] = {0x0B, 0x00, 0x00, 0x00, 0x00};
  uint8_t header_slave[5]  = {0x00};
  uint16_t byte_count;
  int32_t  len = 0;

  HAL_GPIO_WritePin(BLE_PORT, BLE_CS_PIN, GPIO_PIN_RESET);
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

static int32_t BlueNRG_SPI_Write(uint8_t *data1, uint8_t *data2,
                                 uint8_t n1, uint8_t n2)
{
  uint8_t header_master[5] = {0x0A, 0x00, 0x00, 0x00, 0x00};
  uint8_t header_slave[5]  = {0x00};
  int32_t result = -1;
  uint32_t timeout = HAL_GetTick() + 1000U;

  while (HAL_GetTick() < timeout)
  {
    header_master[0] = 0x0A;
    header_master[1] = 0x00; header_master[2] = 0x00;
    header_master[3] = 0x00; header_master[4] = 0x00;

    HAL_GPIO_WritePin(BLE_PORT, BLE_CS_PIN, GPIO_PIN_RESET);
    for (volatile int d = 0; d < 50; d++) __NOP();
    HAL_SPI_TransmitReceive(&hspi1_ble, header_master, header_slave, 5U, 1000U);

    if (header_slave[0] == 0x02U)
    {
      uint8_t wbuf = header_slave[1];
      if (wbuf >= (n1 + n2))
      {
        if (n1 > 0U) HAL_SPI_Transmit(&hspi1_ble, data1, n1, 1000U);
        if (n2 > 0U) HAL_SPI_Transmit(&hspi1_ble, data2, n2, 1000U);
        result = 0;
        HAL_GPIO_WritePin(BLE_PORT, BLE_CS_PIN, GPIO_PIN_SET);
        break;
      }
    }

    HAL_GPIO_WritePin(BLE_PORT, BLE_CS_PIN, GPIO_PIN_SET);

    if (BlueNRG_DataPresent())
    {
      hci_notify_asynch_evt(NULL);
    }
  }

  return result;
}

/* =========================================================================
 * Funciones de bus IO requeridas por tHciIO (hci_tl.h)
 * ========================================================================= */
static int32_t HCI_TL_SPI_Init(void *pConf)
{
  (void)pConf;
  return 0;
}

static int32_t HCI_TL_SPI_Reset(void)
{
  return 0;
}

static int32_t HCI_TL_SPI_Receive(uint8_t *buffer, uint16_t size)
{
  return BlueNRG_SPI_Read_All(buffer, size);
}

static int32_t HCI_TL_SPI_Send(uint8_t *buffer, uint16_t size)
{
  uint8_t n = (size > 255U) ? 255U : (uint8_t)size;
  return BlueNRG_SPI_Write(buffer, NULL, n, 0);
}

static int32_t HCI_TL_GetTick(void)
{
  return (int32_t)HAL_GetTick();
}

/* -------------------------------------------------------------------------
 * hci_tl_lowlevel_init
 * Configura SPI1 y los pines del modulo, registra el bus IO en la pila y
 * fija la prioridad de la IRQ del pin IRQ (no la habilita aqui).
 * ------------------------------------------------------------------------- */
void hci_tl_lowlevel_init(void)
{
  GPIO_InitTypeDef gpio = {0};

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
  (void)HAL_SPI_Init(&hspi1_ble);

  tHciIO fops;
  fops.Init    = HCI_TL_SPI_Init;
  fops.DeInit  = NULL;
  fops.Reset   = HCI_TL_SPI_Reset;
  fops.Receive = HCI_TL_SPI_Receive;
  fops.Send    = HCI_TL_SPI_Send;
  fops.DataAck = NULL;
  fops.GetTick = HCI_TL_GetTick;
  hci_register_io_bus(&fops);

  HAL_NVIC_SetPriority(BLE_IRQ_LINE, 4, 0);
}

void hci_tl_lowlevel_isr(void)
{
  hci_notify_asynch_evt(NULL);
}

/* ISR de la linea EXTI6 (BLE_INT) en el vector seguro. */
/* Guard anti-reentrada para hci_user_evt_proc (lo pueden invocar la ISR de
 * EXTI6 -prioridad alta- y SEC_BLE_Process -tic de TIM7-). */
static volatile uint8_t s_hci_proc_busy = 0U;

static void sec_ble_pump(void)
{
  if (s_hci_proc_busy != 0U) return;   /* ya se esta procesando -> no reentrar */
  s_hci_proc_busy = 1U;
  hci_user_evt_proc();
  s_hci_proc_busy = 0U;
}

void EXTI6_IRQHandler(void)
{
  hci_tl_lowlevel_isr();
  HAL_GPIO_EXTI_IRQHandler(BLE_IRQ_PIN);

  /* Durante el cargador BLE, despacha el evento de inmediato (baja latencia):
   * asi la recepcion de firmware no depende del bucle del NS y es fluida. */
  if ((s_fwu_mode != 0U) && (s_serv_handle != 0U))
  {
    sec_ble_pump();
  }
}

void hci_cmd_resp_wait(uint32_t timeout)
{
  uint32_t tickstart = HAL_GetTick();
  while ((HAL_GetTick() - tickstart) < timeout)
  {
    if (BlueNRG_DataPresent())
    {
      hci_notify_asynch_evt(NULL);
    }
  }
}

void hci_cmd_resp_release(uint32_t flag)
{
  (void)flag;
}

/* =========================================================================
 * CAPA 3 - Gestion de eventos crudos de la pila
 * ========================================================================= */
#define EVT_LE_CONN_COMPLETE      0x01
#define EVT_LE_META_EVENT_CODE    0x3E
#define EVT_DISCONN_COMPLETE      0x05
#define EVT_VENDOR_CODE           0xFF
#define EVT_BLUE_GATT_ATTR_MODIFIED 0x0C01

/* =========================================================================
 * Cargador de firmware por BLE
 *
 * Protocolo (lo conduce el host, p. ej. el script Python con bleak):
 *   CTRL <- START  : [0x01][image_id][size LE32]   image_id: 0=Segura 1=NoSegura
 *   DATA <- trozos : bytes del binario, en orden (Write-With-Response = fiable)
 *   CTRL <- FINISH : [0x02]  -> valida y escribe el magic trailer
 *   CTRL <- ABORT  : [0x03]
 * El Seguro publica estado/progreso en STAT (Read/Notify); el NS lo consulta
 * por el veneer SECURE_FwUpd_GetStatus.
 * ========================================================================= */

/* El estado del cargador vive en las estaticas s_fwu_*; el NS lo lee por el
 * veneer SECURE_FwUpd_GetStatus. */
static void fwu_publish(void) { }

/* Notifica al host (caracteristica STAT) el estado y el progreso (12 bytes). */
static void fwu_notify_status(void)
{
  uint8_t st[12];
  uint32_t pct = (s_fwu_size != 0U) ? ((s_fwu_received * 100U) / s_fwu_size) : 0U;

  st[0]  = s_fwu_state;
  st[1]  = s_fwu_err;
  st[2]  = (uint8_t)(s_fwu_received);
  st[3]  = (uint8_t)(s_fwu_received >> 8);
  st[4]  = (uint8_t)(s_fwu_received >> 16);
  st[5]  = (uint8_t)(s_fwu_received >> 24);
  st[6]  = (uint8_t)(s_fwu_size);
  st[7]  = (uint8_t)(s_fwu_size >> 8);
  st[8]  = (uint8_t)(s_fwu_size >> 16);
  st[9]  = (uint8_t)(s_fwu_size >> 24);
  st[10] = s_fwu_image;
  st[11] = (uint8_t)pct;

  if (s_fwu_stat_handle != 0U)
  {
    aci_gatt_update_char_value(s_fwu_serv_handle, s_fwu_stat_handle, 0, 12, st);
  }
}

/* START: prepara la recepcion de una imagen (imagen + tamano). */
static void fwu_cmd_start(uint8_t *data, uint8_t len)
{
  if (len < 6U)
  {
    s_fwu_err = 1U; s_fwu_state = 6U; fwu_publish(); fwu_notify_status();
    return;
  }

  s_fwu_image    = (data[1] != 0U) ? 1U : 0U;
  s_fwu_size     = (uint32_t)data[2]        | ((uint32_t)data[3] << 8)
                 | ((uint32_t)data[4] << 16) | ((uint32_t)data[5] << 24);
  s_fwu_received = 0U;
  s_fwu_err      = 0U;
  s_fwu_finished = 0U;

  /* Selecciona el slot destino segun la imagen. */
  if (s_fwu_image == 0U) { s_fwu_base = FWU_AREA2_OFF; s_fwu_slot_size = FWU_AREA2_SIZE; }
  else                   { s_fwu_base = FWU_AREA3_OFF; s_fwu_slot_size = FWU_AREA3_SIZE; }

  /* El tamano debe caber dejando sitio al magic trailer (16 bytes). */
  if ((s_fwu_size == 0U) || (s_fwu_size > (s_fwu_slot_size - 16U)))
  {
    s_fwu_err = 3U; s_fwu_state = 6U; fwu_publish(); fwu_notify_status();
    return;
  }

  /* Borrado PEREZOSO: no se borra nada aqui (borrar todo el slot bloquearia el
   * BLE y caeria la conexion). Se borra sector a sector segun llegan los datos
   * (ver fwu_data), manteniendo viva la pila BLE entre sectores. */
  SEC_OSPI_Init();
  s_fwu_erase_ptr = s_fwu_base;   /* nada borrado todavia */

  s_fwu_state = 3U;   /* recibiendo */
  fwu_publish();
  fwu_notify_status();
}

/* DATA: trozo del binario -> se borra el sector (perezoso) y se programa. */
static void fwu_data(uint8_t *data, uint8_t len)
{
  uint32_t off;
  uint32_t end;

  if (s_fwu_state != 3U) return;   /* ignora si no estamos en recepcion */
  if (len == 0U)        return;

  off = s_fwu_base + s_fwu_received;
  end = off + len;

  /* Borra (perezoso) los sectores que cubren [off, end) aun no borrados. */
  while (s_fwu_erase_ptr < end)
  {
    if (SEC_OSPI_EraseSector(s_fwu_erase_ptr) != 0)
    {
      s_fwu_err = 4U; s_fwu_state = 6U; fwu_publish(); fwu_notify_status();
      return;
    }
    s_fwu_erase_ptr += FWU_SECTOR;
  }

  /* Programa el trozo en su offset dentro del slot. */
  if (SEC_OSPI_Program(off, data, len) != 0)
  {
    s_fwu_err = 5U; s_fwu_state = 6U; fwu_publish(); fwu_notify_status();
    return;
  }

  s_fwu_received += len;
  fwu_publish();

  /* Actualiza STAT en CADA trozo: el host lee 'received' y no envia el
   * siguiente hasta que avanza (control de flujo a nivel de aplicacion, evita
   * desbordar la cola de eventos del controlador BLE y perder datos). */
  fwu_notify_status();
}

/* FINISH: valida, escribe el magic trailer y deja la imagen lista para MCUboot. */
static void fwu_cmd_finish(void)
{
  uint32_t trailer_off;
  uint32_t trailer_sector;

  if ((s_fwu_size == 0U) || (s_fwu_received < s_fwu_size))
  {
    s_fwu_err = 2U; s_fwu_state = 6U;   /* tamano incompleto */
    fwu_publish(); fwu_notify_status();
    return;
  }

  s_fwu_state = 4U;   /* programando (trailer) */
  fwu_publish();

  /* El magic trailer va en los ultimos 16 bytes del slot. Su sector debe estar
   * borrado: si el borrado perezoso no llego hasta el (imagen pequena), borralo. */
  trailer_off    = s_fwu_base + s_fwu_slot_size - 16U;
  trailer_sector = trailer_off & ~(FWU_SECTOR - 1U);
  if (s_fwu_erase_ptr <= trailer_sector)
  {
    if (SEC_OSPI_EraseSector(trailer_sector) != 0)
    {
      s_fwu_err = 6U; s_fwu_state = 6U; fwu_publish(); fwu_notify_status();
      return;
    }
    s_fwu_erase_ptr = trailer_sector + FWU_SECTOR;
  }

  if (SEC_OSPI_Program(trailer_off, (const uint8_t *)FWU_MAGIC_TRAILER,
                       sizeof(FWU_MAGIC_TRAILER)) != 0)
  {
    s_fwu_err = 7U; s_fwu_state = 6U; fwu_publish(); fwu_notify_status();
    return;
  }

  s_fwu_state    = 5U;   /* hecho: imagen + trailer escritos */
  s_fwu_finished = 1U;
  s_fwu_done_seq++;
  fwu_publish();
  fwu_notify_status();
}

/* ABORT: cancela la transferencia en curso. */
static void fwu_cmd_abort(void)
{
  s_fwu_received = 0U;
  s_fwu_size     = 0U;
  s_fwu_err      = 0U;
  s_fwu_finished = 0U;
  s_fwu_state    = (s_connected ? 2U : 1U);
  fwu_publish();
  fwu_notify_status();
}

/* Procesa una escritura del movil sobre la caracteristica de comando o la
 * caracteristica LED del Nordic LBS, y actua sobre el LED rojo (PD3). */
static void Process_Cmd_Write(uint16_t attr_handle, uint8_t len, uint8_t *data)
{
  /* --- Cargador de firmware por BLE (solo si el servicio se creo) --- */
  if ((s_fwu_ctrl_handle != 0U) && (attr_handle == (s_fwu_ctrl_handle + 1U)))
  {
    if (len < 1U) return;
    switch (data[0])
    {
      case FWU_CMD_START:  fwu_cmd_start(data, len); break;
      case FWU_CMD_FINISH: fwu_cmd_finish();         break;
      case FWU_CMD_ABORT:  fwu_cmd_abort();          break;
      default: break;
    }
    return;
  }
  if ((s_fwu_data_handle != 0U) && (attr_handle == (s_fwu_data_handle + 1U)))
  {
    fwu_data(data, len);
    return;
  }

  if (len < 1U) return;
  uint8_t cmd = data[0];

  if (attr_handle == (s_cmd_char_handle + 1U))
  {
    if (cmd == 0x01U)
    {
      HAL_GPIO_WritePin(PORT_RED, LED_RED, GPIO_PIN_RESET);  /* encender */
    }
    else if (cmd == 0x00U)
    {
      HAL_GPIO_WritePin(PORT_RED, LED_RED, GPIO_PIN_SET);    /* apagar */
    }
    else if (cmd == 0x02U)
    {
      HAL_GPIO_TogglePin(PORT_RED, LED_RED);
    }
  }
  else if (attr_handle == (s_lbs_led_handle + 1U))
  {
    if (cmd != 0x00U)
    {
      HAL_GPIO_WritePin(PORT_RED, LED_RED, GPIO_PIN_RESET);  /* encender */
    }
    else
    {
      HAL_GPIO_WritePin(PORT_RED, LED_RED, GPIO_PIN_SET);    /* apagar */
    }
  }
}

/* Funcion registrada en hci_init: parsea cada paquete de evento HCI crudo. */
static void BLE_Event_CB(void *pckt)
{
  uint8_t *p = (uint8_t *)pckt;
  uint8_t  evt_code = p[1];
  uint8_t *params   = &p[3];

  if (evt_code == EVT_DISCONN_COMPLETE)
  {
    s_connected       = 0U;
    s_set_connectable = 1U;
  }
  else if (evt_code == EVT_LE_META_EVENT_CODE)
  {
    if (params[0] == EVT_LE_CONN_COMPLETE)
    {
      s_conn_handle = (uint16_t)params[2] | ((uint16_t)params[3] << 8);
      s_connected   = 1U;
    }
  }
  else if (evt_code == EVT_VENDOR_CODE)
  {
    uint16_t ecode = (uint16_t)params[0] | ((uint16_t)params[1] << 8);

    if (ecode == EVT_BLUE_GATT_ATTR_MODIFIED)
    {
      uint16_t attr_handle = (uint16_t)params[4] | ((uint16_t)params[5] << 8);
      uint8_t  data_len    = params[6];
      uint8_t *data        = &params[9];
      Process_Cmd_Write(attr_handle, data_len, data);
    }
  }
}

/* =========================================================================
 * CAPA 2/3 - Arranque de la pila y creacion del servicio GATT
 * ========================================================================= */
static void Set_Connectable(void)
{
  uint8_t local_name[1 + BLE_DEVICE_NAME_LEN] =
      { AD_TYPE_COMPLETE_LOCAL_NAME, BLE_DEVICE_NAME };

  aci_gap_set_non_discoverable();
  hci_le_set_scan_resp_data(0, NULL);

  tBleStatus ret = aci_gap_set_discoverable(
      ADV_IND, 0x0030, 0x0060, PUBLIC_ADDR, NO_WHITE_LIST_USE,
      sizeof(local_name), (const char *)local_name, 0, NULL, 0, 0);

  if (ret == 0x0CU)
  {
    aci_gap_set_non_discoverable();
    BLE_Delay_ms(10);
    ret = aci_gap_set_discoverable(
        ADV_IND, 0x0030, 0x0060, PUBLIC_ADDR, NO_WHITE_LIST_USE,
        sizeof(local_name), (const char *)local_name, 0, NULL, 0, 0);
  }
  (void)ret;
}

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
  const uint8_t desc_uuid[2]   = {0x01, 0x29};
  uint16_t desc_handle;
  tBleStatus ret;

  ret = aci_gatt_add_serv(UUID_TYPE_128, serv_uuid,
                          PRIMARY_SERVICE, 20, &s_serv_handle);
  if (ret != BLE_STATUS_SUCCESS) return HAL_ERROR;

  ret = aci_gatt_add_char(s_serv_handle, UUID_TYPE_128, msg_uuid,
                          BLE_MSG_MAX_LEN, CHAR_PROP_NOTIFY,
                          ATTR_PERMISSION_NONE, GATT_DONT_NOTIFY_EVENTS,
                          16, 1, &s_msg_char_handle);
  if (ret != BLE_STATUS_SUCCESS) return HAL_ERROR;
  aci_gatt_add_char_desc(s_serv_handle, s_msg_char_handle,
                         UUID_TYPE_16, desc_uuid,
                         16, 7, (const void *)"Mensaje",
                         ATTR_PERMISSION_NONE, ATTR_ACCESS_READ_ONLY,
                         GATT_DONT_NOTIFY_EVENTS, 16, 0, &desc_handle);

  ret = aci_gatt_add_char(s_serv_handle, UUID_TYPE_128, light_uuid,
                          1, CHAR_PROP_READ | CHAR_PROP_NOTIFY,
                          ATTR_PERMISSION_NONE, GATT_DONT_NOTIFY_EVENTS,
                          16, 0, &s_light_char_handle);
  if (ret != BLE_STATUS_SUCCESS) return HAL_ERROR;
  aci_gatt_add_char_desc(s_serv_handle, s_light_char_handle,
                         UUID_TYPE_16, desc_uuid,
                         16, 13, (const void *)"Nivel de luz",
                         ATTR_PERMISSION_NONE, ATTR_ACCESS_READ_ONLY,
                         GATT_DONT_NOTIFY_EVENTS, 16, 0, &desc_handle);

  ret = aci_gatt_add_char(s_serv_handle, UUID_TYPE_128, pos_uuid,
                          1, CHAR_PROP_READ | CHAR_PROP_NOTIFY,
                          ATTR_PERMISSION_NONE, GATT_DONT_NOTIFY_EVENTS,
                          16, 0, &s_pos_char_handle);
  if (ret != BLE_STATUS_SUCCESS) return HAL_ERROR;
  aci_gatt_add_char_desc(s_serv_handle, s_pos_char_handle,
                         UUID_TYPE_16, desc_uuid,
                         16, 8, (const void *)"Posicion",
                         ATTR_PERMISSION_NONE, ATTR_ACCESS_READ_ONLY,
                         GATT_DONT_NOTIFY_EVENTS, 16, 0, &desc_handle);

  ret = aci_gatt_add_char(s_serv_handle, UUID_TYPE_128, cmd_uuid,
                          1, CHAR_PROP_WRITE_WITHOUT_RESP,
                          ATTR_PERMISSION_NONE, GATT_NOTIFY_ATTRIBUTE_WRITE,
                          16, 0, &s_cmd_char_handle);
  if (ret != BLE_STATUS_SUCCESS) return HAL_ERROR;
  aci_gatt_add_char_desc(s_serv_handle, s_cmd_char_handle,
                         UUID_TYPE_16, desc_uuid,
                         16, 10, (const void *)"Comando LED",
                         ATTR_PERMISSION_NONE, ATTR_ACCESS_READ_ONLY,
                         GATT_DONT_NOTIFY_EVENTS, 16, 0, &desc_handle);

  ret = aci_gatt_add_serv(UUID_TYPE_128, lbs_serv,
                          PRIMARY_SERVICE, 9, &s_lbs_serv_handle);
  if (ret != BLE_STATUS_SUCCESS) return HAL_ERROR;

  ret = aci_gatt_add_char(s_lbs_serv_handle, UUID_TYPE_128, lbs_led,
                          1, CHAR_PROP_WRITE | CHAR_PROP_WRITE_WITHOUT_RESP,
                          ATTR_PERMISSION_NONE, GATT_NOTIFY_ATTRIBUTE_WRITE,
                          16, 0, &s_lbs_led_handle);
  if (ret != BLE_STATUS_SUCCESS) return HAL_ERROR;

  ret = aci_gatt_add_char(s_lbs_serv_handle, UUID_TYPE_128, lbs_btn,
                          1, CHAR_PROP_READ | CHAR_PROP_NOTIFY,
                          ATTR_PERMISSION_NONE, GATT_DONT_NOTIFY_EVENTS,
                          16, 0, &s_lbs_button_handle);
  if (ret != BLE_STATUS_SUCCESS) return HAL_ERROR;

  return HAL_OK;
}

/* Crea el servicio GATT de actualizacion de firmware: CTRL (write), DATA
 * (write, longitud variable hasta FWU_DATA_MAX) y STAT (read+notify). */
static HAL_StatusTypeDef Add_FwUpdate_Service(void)
{
  const uint8_t serv_uuid[16] = FWU_SERVICE_UUID;
  const uint8_t ctrl_uuid[16] = FWU_CTRL_UUID;
  const uint8_t data_uuid[16] = FWU_DATA_UUID;
  const uint8_t stat_uuid[16] = FWU_STAT_UUID;
  tBleStatus ret;

  ret = aci_gatt_add_serv(UUID_TYPE_128, serv_uuid,
                          PRIMARY_SERVICE, 10, &s_fwu_serv_handle);
  if (ret != BLE_STATUS_SUCCESS) return HAL_ERROR;

  /* CTRL: comandos START/FINISH/ABORT (escritura con o sin respuesta). */
  ret = aci_gatt_add_char(s_fwu_serv_handle, UUID_TYPE_128, ctrl_uuid,
                          16, CHAR_PROP_WRITE | CHAR_PROP_WRITE_WITHOUT_RESP,
                          ATTR_PERMISSION_NONE, GATT_NOTIFY_ATTRIBUTE_WRITE,
                          16, 1, &s_fwu_ctrl_handle);
  if (ret != BLE_STATUS_SUCCESS) return HAL_ERROR;

  /* DATA: trozos del binario, longitud variable hasta FWU_DATA_MAX. */
  ret = aci_gatt_add_char(s_fwu_serv_handle, UUID_TYPE_128, data_uuid,
                          FWU_DATA_MAX,
                          CHAR_PROP_WRITE | CHAR_PROP_WRITE_WITHOUT_RESP,
                          ATTR_PERMISSION_NONE, GATT_NOTIFY_ATTRIBUTE_WRITE,
                          16, 1, &s_fwu_data_handle);
  if (ret != BLE_STATUS_SUCCESS) return HAL_ERROR;

  /* STAT: estado + progreso (12 bytes), legible y notificable. */
  ret = aci_gatt_add_char(s_fwu_serv_handle, UUID_TYPE_128, stat_uuid,
                          12, CHAR_PROP_READ | CHAR_PROP_NOTIFY,
                          ATTR_PERMISSION_NONE, GATT_DONT_NOTIFY_EVENTS,
                          16, 0, &s_fwu_stat_handle);
  if (ret != BLE_STATUS_SUCCESS) return HAL_ERROR;

  return HAL_OK;
}

/* =========================================================================
 * Implementacion publica (la usan los veneers NSC)
 * ========================================================================= */

HAL_StatusTypeDef SEC_BLE_Init(void)
{
  uint8_t bdaddr[6] = { BLE_BDADDR_0, BLE_BDADDR_1, BLE_BDADDR_2,
                        BLE_BDADDR_3, BLE_BDADDR_4, BLE_BDADDR_5 };
  uint8_t dev_name[BLE_DEVICE_NAME_LEN] = { BLE_DEVICE_NAME };
  tBleStatus ret;

  hci_init(BLE_Event_CB, NULL);

  BlueNRG_RST();

  /* Consumir el evento de boot antes de enviar comandos. */
  {
    uint32_t t = HAL_GetTick() + 500U;
    uint8_t boot_buf[8];

    while (BlueNRG_DataPresent() == 0U && HAL_GetTick() < t) { /* espera */ }

    while (BlueNRG_DataPresent())
    {
      (void)BlueNRG_SPI_Read_All(boot_buf, sizeof(boot_buf));
      BLE_Delay_ms(5);
    }
  }

  __HAL_GPIO_EXTI_CLEAR_IT(BLE_IRQ_PIN);
  HAL_NVIC_EnableIRQ(BLE_IRQ_LINE);

  ret = aci_hal_write_config_data(CONFIG_DATA_PUBADDR_OFFSET,
                                  CONFIG_DATA_PUBADDR_LEN, bdaddr);
  if (ret != BLE_STATUS_SUCCESS)
  {
    return HAL_ERROR;
  }

  ret = aci_gatt_init();
  if (ret != BLE_STATUS_SUCCESS)
  {
    return HAL_ERROR;
  }

  BLE_Delay_ms(20);

  {
    uint8_t tmp[8];
    while (BlueNRG_DataPresent())
    {
      BlueNRG_SPI_Read_All(tmp, sizeof(tmp));
      BLE_Delay_ms(2);
    }
  }

  ret = aci_gap_init_IDB05A1(0x01 /* GAP_PERIPHERAL_ROLE */,
                             0x00 /* privacy disabled */,
                             0x08 /* device_name_char_len */,
                             &s_gap_serv_handle, &s_dev_name_handle,
                             &s_appearance_handle);
  if (ret != BLE_STATUS_SUCCESS)
  {
    return HAL_ERROR;
  }

  aci_gatt_update_char_value(s_gap_serv_handle, s_dev_name_handle,
                             0, BLE_DEVICE_NAME_LEN, dev_name);

  aci_hal_set_tx_power_level(1, 4);

  if (Add_Monitor_Service() != HAL_OK)
  {
    return HAL_ERROR;
  }

  /* Servicio del cargador de firmware por BLE.
   * No fatal: si la tabla GATT del BlueNRG-MS no admite mas atributos, se omite
   * el servicio del cargador (handles a 0) pero el monitor sigue funcionando. */
  (void)Add_FwUpdate_Service();

  Set_Connectable();
  s_set_connectable = 0U;

  return HAL_OK;
}

void SEC_BLE_Process(void)
{
  if (s_serv_handle == 0U) return;

  {
    uint8_t guard = 0U;
    while (BlueNRG_DataPresent() && (guard++ < 8U))
    {
      hci_notify_asynch_evt(NULL);
    }
  }

  sec_ble_pump();   /* despacha eventos (guard comun con la ISR de EXTI6) */

  if (s_set_connectable)
  {
    Set_Connectable();
    s_set_connectable = 0U;
  }
}

void SEC_BLE_SendMessage(const char *msg)
{
  if (msg == NULL) return;

  uint8_t len = (uint8_t)strlen(msg);
  if (len > BLE_MSG_MAX_LEN)
  {
    len = BLE_MSG_MAX_LEN;
  }

  aci_gatt_update_char_value(s_serv_handle, s_msg_char_handle,
                             0, len, (uint8_t *)msg);
}

void SEC_BLE_UpdateLight(uint32_t light_pct)
{
  uint8_t v = (light_pct > 100U) ? 100U : (uint8_t)light_pct;
  aci_gatt_update_char_value(s_serv_handle, s_light_char_handle, 0, 1, &v);
}

void SEC_BLE_UpdatePosition(uint8_t pos_code)
{
  aci_gatt_update_char_value(s_serv_handle, s_pos_char_handle, 0, 1, &pos_code);
}

uint8_t SEC_BLE_IsConnected(void)
{
  return s_connected;
}

void SEC_BLE_Stop(void)
{
  if (s_serv_handle == 0U) return;

  if (s_connected)
  {
    aci_gap_terminate(s_conn_handle, 0x13 /* remote user terminated */);
    s_connected = 0U;
  }

  aci_gap_set_non_discoverable();
  s_set_connectable = 0U;
}

void SEC_BLE_Restart(void)
{
  if (s_serv_handle == 0U) return;
  Set_Connectable();
  s_set_connectable = 0U;
}

/* =========================================================================
 * Cargador de firmware por BLE conducido por veneers
 *
 * El NS llama SEC_FwUpd_Start/Stop (via veneers) y bombea la pila con
 * SECURE_BLE_Process; la recepcion (START/DATA/FINISH) la atienden los
 * callbacks de evento, y la ISR de EXTI6 despacha de inmediato cuando
 * s_fwu_mode esta activo. El NS lee el estado con SEC_FwUpd_GetStatus.
 * ========================================================================= */

/* Arranca el modo cargador: levanta el BLE (una vez) y resetea el estado. */
void SEC_FwUpd_Start(void)
{
  if (s_serv_handle == 0U)
  {
    if (SEC_BLE_Init() != HAL_OK)
    {
      s_fwu_state = 6U;   /* error */
      s_fwu_err   = 9U;   /* fallo init BLE */
      return;
    }
  }
  else
  {
    SEC_BLE_Restart();
  }

  s_fwu_state    = 1U;   /* advertising */
  s_fwu_image    = 0U;
  s_fwu_size     = 0U;
  s_fwu_received = 0U;
  s_fwu_err      = 0U;
  s_fwu_finished = 0U;
  s_fwu_mode     = 1U;
}

/* Detiene el modo cargador (para BLE / advertising). */
void SEC_FwUpd_Stop(void)
{
  if (s_fwu_mode != 0U)
  {
    SEC_BLE_Stop();
    s_fwu_mode  = 0U;
    s_fwu_state = 0U;
  }
}

/* Devuelve el estado/progreso del cargador (lo invoca el veneer). */
void SEC_FwUpd_GetStatus(uint32_t *state, uint32_t *image, uint32_t *size,
                         uint32_t *received, uint32_t *err, uint32_t *done_seq)
{
  if ((s_fwu_mode != 0U) && (s_fwu_state < 3U))
  {
    s_fwu_state = SEC_BLE_IsConnected() ? 2U : 1U;
  }
  if (state    != 0) *state    = s_fwu_state;
  if (image    != 0) *image    = s_fwu_image;
  if (size     != 0) *size     = s_fwu_size;
  if (received != 0) *received = s_fwu_received;
  if (err      != 0) *err      = s_fwu_err;
  if (done_seq != 0) *done_seq = s_fwu_done_seq;
}
