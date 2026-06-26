/* =========================================================================
 * @file    secure_app_nsc.c
 * @brief   Veneers Non-Secure Callable (NSC) de la "App Monitor".
 *
 *          Unico fichero con funciones cmse_nonsecure_entry. Son la frontera
 *          por la que el Mundo No Seguro accede a los perifericos que ahora
 *          viven en el Mundo Seguro (ADC, IMU/I2C, BLE/SPI). Cada veneer que
 *          recibe un puntero del lado NS lo valida con cmse_check_address_range
 *          antes de usarlo, para impedir que el NS engane al Secure y le haga
 *          escribir/leer memoria segura.
 *
 *          El compilador genera el gateway (instruccion SG) y el linker coloca
 *          estos simbolos en la region de veneers (NSC) declarada en
 *          target_cfg.c. El build NS enlaza contra s_veneers.o.
 * ========================================================================= */
#include "secure_app_nsc.h"
#include "secure_adc.h"
#include "secure_imu.h"
#include "secure_ble.h"
#include "secure_button.h"

#include <arm_cmse.h>
#include <string.h>

/* -------------------------------------------------------------------------
 * ptr_is_ns_writable / ptr_is_ns_readable (privadas)
 * Validan que [p, p+len) es memoria accesible desde el lado NO seguro con el
 * permiso pedido. Devuelven 1 si es valido, 0 si no.
 * ------------------------------------------------------------------------- */
static int ptr_is_ns_writable(void *p, size_t len)
{
  return (cmse_check_address_range(p, len,
            CMSE_NONSECURE | CMSE_MPU_READWRITE) != NULL) ? 1 : 0;
}

static int ptr_is_ns_readable(const void *p, size_t len)
{
  return (cmse_check_address_range((void *)p, len,
            CMSE_NONSECURE | CMSE_MPU_READ) != NULL) ? 1 : 0;
}

/* =========================================================================
 * Inicializacion conjunta de perifericos seguros
 * ========================================================================= */
__attribute__((cmse_nonsecure_entry))
HAL_StatusTypeDef SECURE_Periph_Init(void)
{
  /* GPIOG (BLE + LED verde NS) requiere VddIO2; como GPIOG pasa en parte a
   * seguro, lo habilitamos desde el lado seguro. PWR esta en el HAL seguro. */
  HAL_PWREx_EnableVddIO2();

  /* Boton USER + LED rojo (EXTI13). */
  SEC_BUTTON_Init();

  /* ADC del fotorresistor. */
  if (SEC_ADC_Init() != HAL_OK)
  {
    return HAL_ERROR;
  }

  /* IMU LSM6DSO (I2C1 + DMA). */
  if (SEC_IMU_Init() != HAL_OK)
  {
    return HAL_ERROR;
  }
  if (SEC_IMU_Config() != HAL_OK)
  {
    return HAL_ERROR;
  }

  return HAL_OK;
}

/* =========================================================================
 * ADC
 * ========================================================================= */
__attribute__((cmse_nonsecure_entry))
HAL_StatusTypeDef SECURE_ADC_Read(ADC_ResultTypeDef *result)
{
  if (!ptr_is_ns_writable(result, sizeof(*result)))
  {
    return HAL_ERROR;
  }
  return SEC_ADC_Read(result);
}

/* =========================================================================
 * IMU
 * ========================================================================= */
__attribute__((cmse_nonsecure_entry))
HAL_StatusTypeDef SECURE_IMU_StartReadDMA(void)
{
  return SEC_IMU_StartReadDMA();
}

__attribute__((cmse_nonsecure_entry))
uint32_t SECURE_IMU_GetState(void)
{
  return (uint32_t)SEC_IMU_GetState();
}

__attribute__((cmse_nonsecure_entry))
HAL_StatusTypeDef SECURE_IMU_GetData(IMU_DataTypeDef *data)
{
  if (!ptr_is_ns_writable(data, sizeof(*data)))
  {
    return HAL_ERROR;
  }
  return SEC_IMU_GetData(data);
}

__attribute__((cmse_nonsecure_entry))
HAL_StatusTypeDef SECURE_IMU_CalibrateGyro(void)
{
  return SEC_IMU_CalibrateGyro();
}

/* =========================================================================
 * BLE
 * ========================================================================= */
__attribute__((cmse_nonsecure_entry))
HAL_StatusTypeDef SECURE_BLE_Init(void)
{
  return SEC_BLE_Init();
}

__attribute__((cmse_nonsecure_entry))
void SECURE_BLE_Process(void)
{
  SEC_BLE_Process();
}

__attribute__((cmse_nonsecure_entry))
void SECURE_BLE_SendMessage(const char *msg)
{
  if (msg == NULL) return;

  /* Validar la cadena entrante del NS: longitud acotada a BLE_MSG_MAX_LEN+1.
   * Copiamos a un buffer seguro para no operar directamente sobre memoria NS
   * mientras la pila la procesa. */
  if (!ptr_is_ns_readable(msg, 1))
  {
    return;
  }

  char local[BLE_MSG_MAX_LEN + 1];
  size_t i = 0U;
  for (; i < BLE_MSG_MAX_LEN; i++)
  {
    if (!ptr_is_ns_readable(&msg[i], 1))
    {
      return;   /* fuera del rango NS valido */
    }
    local[i] = msg[i];
    if (msg[i] == '\0')
    {
      break;
    }
  }
  local[(i < BLE_MSG_MAX_LEN) ? i : BLE_MSG_MAX_LEN] = '\0';

  SEC_BLE_SendMessage(local);
}

__attribute__((cmse_nonsecure_entry))
void SECURE_BLE_UpdateLight(uint32_t light_pct)
{
  SEC_BLE_UpdateLight(light_pct);
}

__attribute__((cmse_nonsecure_entry))
void SECURE_BLE_UpdatePosition(uint8_t pos_code)
{
  SEC_BLE_UpdatePosition(pos_code);
}

__attribute__((cmse_nonsecure_entry))
uint8_t SECURE_BLE_IsConnected(void)
{
  return SEC_BLE_IsConnected();
}

__attribute__((cmse_nonsecure_entry))
void SECURE_BLE_Stop(void)
{
  SEC_BLE_Stop();
}

__attribute__((cmse_nonsecure_entry))
void SECURE_BLE_Restart(void)
{
  SEC_BLE_Restart();
}

/* =========================================================================
 * Veneers: cargador de firmware por BLE
 * Bajo TFM_LVL=1 estos veneers corren PRIVILEGIADOS (cuerpo en .text) y pueden
 * operar la pila BLE y los slots OSPI.
 * ========================================================================= */
__attribute__((cmse_nonsecure_entry))
void SECURE_FwUpd_Start(void)
{
  SEC_FwUpd_Start();
}

__attribute__((cmse_nonsecure_entry))
void SECURE_FwUpd_Stop(void)
{
  SEC_FwUpd_Stop();
}

__attribute__((cmse_nonsecure_entry))
HAL_StatusTypeDef SECURE_FwUpd_GetStatus(SecureFwuStatus_t *st)
{
  if (!ptr_is_ns_writable(st, sizeof(*st))) return HAL_ERROR;
  SEC_FwUpd_GetStatus(&st->state, &st->image, &st->size,
                      &st->received, &st->err, &st->done_seq);
  return HAL_OK;
}

