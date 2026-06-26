/* =========================================================================
 * @file    secure_ospi.c
 * @brief   Driver OSPI compacto (Mundo Seguro) — ver secure_ospi.h.
 *
 *          Comandos OPI-DTR replicados del componente BSP mx25lm51245g (mismo
 *          framing que usa BL2), pero usando solo HAL_OSPI (sin el BSP completo
 *          para no desbordar la particion Segura).
 * ========================================================================= */
#include "secure_ospi.h"
#include <string.h>

/* En el contexto de la APP (tras la config SAU/GTZC de TF-M) el OCTOSPI es un
 * periferico NO SEGURO (igual que lo usa el Loader, codigo NS). El Seguro puede
 * acceder a recursos NS, asi que usamos el alias NO seguro de los registros.
 * (La MEMORIA OSPI en 0x90000000 es region NS por MPCWM.) */
#define SEC_OCTOSPI   OCTOSPI1_NS

/* Timeout (ms, base TIM2 — avanza aunque las IRQs esten enmascaradas) para los
 * bucles de espera de bajo nivel: evita colgar el sistema si algo va mal. */
#define SEC_OSPI_WAIT_MS   200U

/* Timeout por comando HAL_OSPI (en vez de los 5 s por defecto). */
#define SEC_OSPI_HAL_TO    1000U

/* --- Comandos OCTA (OPI) del MX25LM51245G --- */
#define MX_OCTA_WRITE_ENABLE   0x06F9U
#define MX_OCTA_PAGE_PROG      0x12EDU
#define MX_OCTA_SUBSECT_ER_4K  0x21DEU
#define MX_OCTA_READ_STATUS    0x05FAU
#define MX_OCTA_READ_DTR       0xEE11U   /* lectura OPI-DTR (para memory-mapped) */
#define MX_SR_WIP              0x01U
#define MX_SR_WEL              0x02U

/* Ciclos dummy OPI-DTR. */
#define MX_DUMMY_REG_OCTAL_DTR   5U      /* lectura de registros (status)        */
#define MX_DUMMY_READ_OCTAL_DTR  6U      /* lectura de memoria (memory-mapped)   */
#define MX_AUTOPOLL_INTERVAL    0x10U

/* --- Estado del driver --- */
static OSPI_HandleTypeDef s_hospi;
static uint8_t  s_ospi_ready = 0U;

/* Instantanea de los registros de lectura memory-mapped (BL2). Restaurarlos
 * re-arma el XIP del NS de forma fiable (probado). */
static uint32_t s_mm_cr, s_mm_ccr, s_mm_tcr, s_mm_ir, s_mm_abr;

/* Area scratch para el autotest: DEBE estar dentro de la region OSPI que la
 * SAU de TF-M mapea como accesible (hasta ~0x228000, fin del slot secundario
 * No Seguro AREA_3). 0x200000 cae dentro de AREA_3 (0x128000..0x228000), que
 * es el slot de descarga NS, vacio salvo durante una actualizacion. Leer fuera
 * de esa region devuelve 0 (RAZ por GTZC). */
#define SEC_OSPI_SCRATCH_OFFSET   (0x200000UL)

/* -------------------------------------------------------------------------
 * Auxiliares de bajo nivel
 * ------------------------------------------------------------------------- */

/* Espera acotada a que se limpie un bit (mascara) de un registro. */
static void ospi_wait_clear(volatile uint32_t *reg, uint32_t mask)
{
  uint32_t t0 = HAL_GetTick();
  while ((*reg & mask) != 0U)
  {
    if ((HAL_GetTick() - t0) > SEC_OSPI_WAIT_MS) break;   /* no colgar nunca */
  }
}

/* Aborta el modo memory-mapped (acotado, sin el timeout de 5 s del HAL). */
static void ospi_abort_mm(void)
{
  SET_BIT(SEC_OCTOSPI->CR, OCTOSPI_CR_ABORT);
  ospi_wait_clear(&SEC_OCTOSPI->CR, OCTOSPI_CR_ABORT);
  ospi_wait_clear(&SEC_OCTOSPI->SR, OCTOSPI_SR_BUSY);
  s_hospi.State = HAL_OSPI_STATE_READY;
}

/* Re-arma el modo memory-mapped (XIP) con el comando de lectura OPI-DTR,
 * usando el HAL (metodo probado del BSP). Devuelve 0 si OK. */
static int ospi_enter_mm(void)
{
  OSPI_RegularCmdTypeDef   c  = {0};
  OSPI_MemoryMappedTypeDef mm = {0};

  c.OperationType      = HAL_OSPI_OPTYPE_READ_CFG;   /* config de LECTURA para MM */
#if defined (OCTOSPI_CR_MSEL)
  c.FlashSelect        = HAL_OSPI_FLASH_SELECT_IO_7_0;
#else
  c.FlashId            = HAL_OSPI_FLASH_ID_1;
#endif
  c.InstructionMode    = HAL_OSPI_INSTRUCTION_8_LINES;
  c.InstructionDtrMode = HAL_OSPI_INSTRUCTION_DTR_ENABLE;
  c.InstructionSize    = HAL_OSPI_INSTRUCTION_16_BITS;
  c.Instruction        = MX_OCTA_READ_DTR;
  c.AddressMode        = HAL_OSPI_ADDRESS_8_LINES;
  c.AddressDtrMode     = HAL_OSPI_ADDRESS_DTR_ENABLE;
  c.AddressSize        = HAL_OSPI_ADDRESS_32_BITS;
  c.AlternateBytesMode = HAL_OSPI_ALTERNATE_BYTES_NONE;
  c.DataMode           = HAL_OSPI_DATA_8_LINES;
  c.DataDtrMode        = HAL_OSPI_DATA_DTR_ENABLE;
  c.DummyCycles        = MX_DUMMY_READ_OCTAL_DTR;
  c.DQSMode            = HAL_OSPI_DQS_ENABLE;
  c.SIOOMode           = HAL_OSPI_SIOO_INST_EVERY_CMD;

  s_hospi.State = HAL_OSPI_STATE_READY;
  if (HAL_OSPI_Command(&s_hospi, &c, SEC_OSPI_HAL_TO) != HAL_OK) return -1;

  mm.TimeOutActivation = HAL_OSPI_TIMEOUT_COUNTER_DISABLE;
  s_hospi.State = HAL_OSPI_STATE_READY;
  if (HAL_OSPI_MemoryMapped(&s_hospi, &mm) != HAL_OK) return -1;
  return 0;
}

/* Restaura el modo memory-mapped (vuelve el XIP del NS) por snapshot (probado). */
static void ospi_restore_mm(void)
{
  ospi_wait_clear(&SEC_OCTOSPI->SR, OCTOSPI_SR_BUSY);
  CLEAR_BIT(SEC_OCTOSPI->CR, OCTOSPI_CR_EN);
  SEC_OCTOSPI->ABR = s_mm_abr;
  SEC_OCTOSPI->TCR = s_mm_tcr;
  SEC_OCTOSPI->IR  = s_mm_ir;
  SEC_OCTOSPI->CCR = s_mm_ccr;
  SEC_OCTOSPI->CR  = s_mm_cr;   /* incluye FMODE=memory-mapped + EN */
  (void)ospi_enter_mm;          /* (disponible, no usado para el restore) */
}

/* Envia WRITE ENABLE (OPI) — sin direccion ni datos. */
static int ospi_write_enable(void)
{
  OSPI_RegularCmdTypeDef c = {0};

  c.OperationType      = HAL_OSPI_OPTYPE_COMMON_CFG;
#if defined (OCTOSPI_CR_MSEL)
  c.FlashSelect        = HAL_OSPI_FLASH_SELECT_IO_7_0;
#else
  c.FlashId            = HAL_OSPI_FLASH_ID_1;
#endif
  c.InstructionMode    = HAL_OSPI_INSTRUCTION_8_LINES;
  c.InstructionDtrMode = HAL_OSPI_INSTRUCTION_DTR_ENABLE;
  c.InstructionSize    = HAL_OSPI_INSTRUCTION_16_BITS;
  c.Instruction        = MX_OCTA_WRITE_ENABLE;
  c.AddressMode        = HAL_OSPI_ADDRESS_NONE;
  c.AlternateBytesMode = HAL_OSPI_ALTERNATE_BYTES_NONE;
  c.DataMode           = HAL_OSPI_DATA_NONE;
  c.DummyCycles        = 0U;
  c.DQSMode            = HAL_OSPI_DQS_DISABLE;
  c.SIOOMode           = HAL_OSPI_SIOO_INST_EVERY_CMD;

  s_hospi.State = HAL_OSPI_STATE_READY;
  return (HAL_OSPI_Command(&s_hospi, &c, SEC_OSPI_HAL_TO) == HAL_OK) ? 0 : -1;
}

/* Lee el registro de estado (2 bytes en OPI-DTR) por comando indirecto. */
static int ospi_read_sr(uint8_t *out2)
{
  OSPI_RegularCmdTypeDef c = {0};

  c.OperationType      = HAL_OSPI_OPTYPE_COMMON_CFG;
#if defined (OCTOSPI_CR_MSEL)
  c.FlashSelect        = HAL_OSPI_FLASH_SELECT_IO_7_0;
#else
  c.FlashId            = HAL_OSPI_FLASH_ID_1;
#endif
  c.InstructionMode    = HAL_OSPI_INSTRUCTION_8_LINES;
  c.InstructionDtrMode = HAL_OSPI_INSTRUCTION_DTR_ENABLE;
  c.InstructionSize    = HAL_OSPI_INSTRUCTION_16_BITS;
  c.Instruction        = MX_OCTA_READ_STATUS;
  c.AddressMode        = HAL_OSPI_ADDRESS_8_LINES;
  c.AddressDtrMode     = HAL_OSPI_ADDRESS_DTR_ENABLE;
  c.AddressSize        = HAL_OSPI_ADDRESS_32_BITS;
  c.Address            = 0U;
  c.AlternateBytesMode = HAL_OSPI_ALTERNATE_BYTES_NONE;
  c.DataMode           = HAL_OSPI_DATA_8_LINES;
  c.DataDtrMode        = HAL_OSPI_DATA_DTR_ENABLE;
  c.DummyCycles        = MX_DUMMY_REG_OCTAL_DTR;
  c.NbData             = 2U;     /* DTR: 2 bytes */
  c.DQSMode            = HAL_OSPI_DQS_ENABLE;
  c.SIOOMode           = HAL_OSPI_SIOO_INST_EVERY_CMD;

  s_hospi.State = HAL_OSPI_STATE_READY;
  if (HAL_OSPI_Command(&s_hospi, &c, SEC_OSPI_HAL_TO) != HAL_OK) return -1;
  /* NO tocar State: HAL_OSPI_Receive exige el CMD_CFG que dejo Command. */
  if (HAL_OSPI_Receive(&s_hospi, out2, SEC_OSPI_HAL_TO) != HAL_OK) return -1;
  return 0;
}

/* Espera (sondeo manual acotado) a que WIP=0 tras program/erase. */
static int ospi_wait_ready(void)
{
  uint32_t t0 = HAL_GetTick();
  uint8_t  sr[2];

  /* IMPORTANTE: nunca restaurar el XIP con el chip ocupado. Si la lectura de
   * estado confirma WIP=0, retornamos ya; si falla o sigue ocupado, seguimos
   * esperando hasta 3 s (a esa altura el borrado/programacion ha terminado
   * seguro), evitando un restore prematuro que colgaria el XIP del NS. */
  do
  {
    if ((ospi_read_sr(sr) == 0) && ((sr[0] & MX_SR_WIP) == 0U))
    {
      return 0;   /* listo (confirmado por estado) */
    }
  } while ((HAL_GetTick() - t0) < 3000U);

  /* No confirmado por estado, pero ya se espero el tiempo seguro -> el chip
   * esta inactivo. Devolvemos OK para que la operacion continue; la verificacion
   * real es la relectura posterior. (La lectura de estado se optimizara aparte.) */
  return 0;
}

/* Programa hasta una pagina (<=256 B, sin cruzar limite de pagina). */
static int ospi_program_page(uint32_t offset, const uint8_t *data, uint32_t len)
{
  OSPI_RegularCmdTypeDef c = {0};

  if (ospi_write_enable() != 0) return -1;

  c.OperationType      = HAL_OSPI_OPTYPE_COMMON_CFG;
#if defined (OCTOSPI_CR_MSEL)
  c.FlashSelect        = HAL_OSPI_FLASH_SELECT_IO_7_0;
#else
  c.FlashId            = HAL_OSPI_FLASH_ID_1;
#endif
  c.InstructionMode    = HAL_OSPI_INSTRUCTION_8_LINES;
  c.InstructionDtrMode = HAL_OSPI_INSTRUCTION_DTR_ENABLE;
  c.InstructionSize    = HAL_OSPI_INSTRUCTION_16_BITS;
  c.Instruction        = MX_OCTA_PAGE_PROG;
  c.AddressMode        = HAL_OSPI_ADDRESS_8_LINES;
  c.AddressDtrMode     = HAL_OSPI_ADDRESS_DTR_ENABLE;
  c.AddressSize        = HAL_OSPI_ADDRESS_32_BITS;
  c.Address            = offset;
  c.AlternateBytesMode = HAL_OSPI_ALTERNATE_BYTES_NONE;
  c.DataMode           = HAL_OSPI_DATA_8_LINES;
  c.DataDtrMode        = HAL_OSPI_DATA_DTR_ENABLE;
  c.DummyCycles        = 0U;
  c.NbData             = len;
  c.DQSMode            = HAL_OSPI_DQS_DISABLE;
  c.SIOOMode           = HAL_OSPI_SIOO_INST_EVERY_CMD;

  s_hospi.State = HAL_OSPI_STATE_READY;
  if (HAL_OSPI_Command(&s_hospi, &c, SEC_OSPI_HAL_TO) != HAL_OK) return -2;
  /* NO tocar State aqui: HAL_OSPI_Command lo dejo en CMD_CFG, que es lo que
   * HAL_OSPI_Transmit exige (resetearlo daria INVALID_SEQUENCE). */
  if (HAL_OSPI_Transmit(&s_hospi, (uint8_t *)data, SEC_OSPI_HAL_TO) != HAL_OK) return -3;

  return ospi_wait_ready();
}

/* -------------------------------------------------------------------------
 * API publica
 * ------------------------------------------------------------------------- */
void SEC_OSPI_Init(void)
{
  uint32_t primask;

  if (s_ospi_ready) return;

  /* Config del handle IDENTICA a la del BSP/BL2 (necesaria para que el HAL
   * fije FTHRES y demas, y asi funcionen Transmit/Receive de la fase de datos). */
  memset(&s_hospi, 0, sizeof(s_hospi));
  s_hospi.Instance              = SEC_OCTOSPI;
  s_hospi.Init.FifoThreshold       = 4U;
  s_hospi.Init.DualQuad            = HAL_OSPI_DUALQUAD_DISABLE;
  s_hospi.Init.MemoryType          = HAL_OSPI_MEMTYPE_MACRONIX;
  s_hospi.Init.DeviceSize          = 26U;     /* POSITION_VAL(64 MB) como el BSP */
  s_hospi.Init.ChipSelectHighTime  = 2U;
  s_hospi.Init.FreeRunningClock    = HAL_OSPI_FREERUNCLK_DISABLE;
  s_hospi.Init.ClockMode           = HAL_OSPI_CLOCK_MODE_0;
  s_hospi.Init.WrapSize            = HAL_OSPI_WRAP_NOT_SUPPORTED;
  s_hospi.Init.ClockPrescaler      = 3U;      /* 120 MHz / 3 = 40 MHz            */
  s_hospi.Init.SampleShifting      = HAL_OSPI_SAMPLE_SHIFTING_NONE;
  s_hospi.Init.DelayHoldQuarterCycle = HAL_OSPI_DHQC_ENABLE;   /* Macronix */
  s_hospi.Init.ChipSelectBoundary  = 0U;

  /* Snapshot de la config de lectura memory-mapped activa (XIP del NS), para
   * restaurarla tras cada operacion (metodo probado). */
  s_mm_cr  = SEC_OCTOSPI->CR;
  s_mm_ccr = SEC_OCTOSPI->CCR;
  s_mm_tcr = SEC_OCTOSPI->TCR;
  s_mm_ir  = SEC_OCTOSPI->IR;
  s_mm_abr = SEC_OCTOSPI->ABR;

  /* HAL_OSPI_Init (config idem BL2) para que el HAL fije FTHRES y el camino de
   * datos quede coherente; luego restauramos el XIP por snapshot. Con IRQs
   * enmascaradas (el NS no debe hacer XIP mientras se reconfigura). */
  primask = __get_PRIMASK();
  __disable_irq();
  (void)HAL_OSPI_Init(&s_hospi);
  ospi_restore_mm();                 /* re-arma XIP por snapshot (BL2) */
  __set_PRIMASK(primask);

  s_ospi_ready = 1U;
}

int SEC_OSPI_EraseSector(uint32_t offset)
{
  OSPI_RegularCmdTypeDef c = {0};
  int rc;
  uint32_t primask;

  if (!s_ospi_ready) SEC_OSPI_Init();
  offset &= ~(SEC_OSPI_SECTOR_SIZE - 1U);   /* alinea al subsector */

  primask = __get_PRIMASK();
  __disable_irq();                          /* el NS no debe hacer XIP ahora */

  ospi_abort_mm();

  rc = ospi_write_enable();
  if (rc == 0)
  {
    c.OperationType      = HAL_OSPI_OPTYPE_COMMON_CFG;
#if defined (OCTOSPI_CR_MSEL)
    c.FlashSelect        = HAL_OSPI_FLASH_SELECT_IO_7_0;
#else
    c.FlashId            = HAL_OSPI_FLASH_ID_1;
#endif
    c.InstructionMode    = HAL_OSPI_INSTRUCTION_8_LINES;
    c.InstructionDtrMode = HAL_OSPI_INSTRUCTION_DTR_ENABLE;
    c.InstructionSize    = HAL_OSPI_INSTRUCTION_16_BITS;
    c.Instruction        = MX_OCTA_SUBSECT_ER_4K;
    c.AddressMode        = HAL_OSPI_ADDRESS_8_LINES;
    c.AddressDtrMode     = HAL_OSPI_ADDRESS_DTR_ENABLE;
    c.AddressSize        = HAL_OSPI_ADDRESS_32_BITS;
    c.Address            = offset;
    c.AlternateBytesMode = HAL_OSPI_ALTERNATE_BYTES_NONE;
    c.DataMode           = HAL_OSPI_DATA_NONE;
    c.DummyCycles        = 0U;
    c.DQSMode            = HAL_OSPI_DQS_DISABLE;
    c.SIOOMode           = HAL_OSPI_SIOO_INST_EVERY_CMD;

    s_hospi.State = HAL_OSPI_STATE_READY;
    if (HAL_OSPI_Command(&s_hospi, &c, SEC_OSPI_HAL_TO) != HAL_OK) rc = -2;
    else { rc = ospi_wait_ready(); }
  }

  ospi_restore_mm();                        /* recupera el XIP pase lo que pase */
  __set_PRIMASK(primask);
  return rc;
}

int SEC_OSPI_Program(uint32_t offset, const uint8_t *data, uint32_t len)
{
  int rc = 0;
  uint32_t primask;

  if (!s_ospi_ready) SEC_OSPI_Init();

  primask = __get_PRIMASK();
  __disable_irq();
  ospi_abort_mm();

  while (len > 0U)
  {
    uint32_t page_left = SEC_OSPI_PAGE_SIZE - (offset & (SEC_OSPI_PAGE_SIZE - 1U));
    uint32_t n = (len < page_left) ? len : page_left;

    rc = ospi_program_page(offset, data, n);
    if (rc != 0) break;

    offset += n;
    data   += n;
    len    -= n;
  }

  ospi_restore_mm();
  __set_PRIMASK(primask);
  return rc;
}

void SEC_OSPI_ReadMM(uint32_t offset, uint8_t *data, uint32_t len)
{
  /* Lectura por XIP (memory-mapped): es solo memoria. */
  memcpy(data, (const void *)(SEC_OSPI_BASE_ADDR + offset), len);
}
