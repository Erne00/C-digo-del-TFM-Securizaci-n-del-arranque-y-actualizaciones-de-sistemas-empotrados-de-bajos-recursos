/**
  ******************************************************************************
  * @file    ble_list_utils.h
  * @brief   Utilidades para la lista enlazada del BlueNRG-MS.
  *
  *          Generada a partir de la plantilla ble_list_utils_template.h.
  *          ble_list.c usa las intrinsecas CMSIS __get_PRIMASK / __disable_irq
  *          / __set_PRIMASK. Estas se definen como funciones inline forzadas
  *          en cmsis_compiler.h, que llega a traves del HAL de la familia.
  *
  *          Colocar en: Middlewares/ST/BlueNRG-MS/utils/
  ******************************************************************************
  */
#ifndef __BLE_LIST_UTILS_H
#define __BLE_LIST_UTILS_H

#ifdef __cplusplus
extern "C" {
#endif

/* HAL de la familia STM32L5: arrastra CMSIS (core_cm33.h + cmsis_gcc.h),
 * donde estan __get_PRIMASK, __disable_irq y __set_PRIMASK como
 * __STATIC_FORCEINLINE. Con esto ble_list.c las resuelve sin dejar
 * referencias pendientes al enlazar. */
#include "stm32l5xx_hal.h"

#ifdef __cplusplus
}
#endif

#endif /* __BLE_LIST_UTILS_H */