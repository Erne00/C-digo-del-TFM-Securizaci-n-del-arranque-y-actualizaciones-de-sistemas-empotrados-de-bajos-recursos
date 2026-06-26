# TFM — Arranque y actualización seguros en STM32L562E-DK (V1)

Implementación de referencia (variante **V1**) del Trabajo de Fin de Máster *"Securización del arranque y actualización de sistemas empotrados de bajos recursos"* (Universidad Carlos III de Madrid).

Aplicación de monitorización para una pulsera de actividad sobre la placa **STM32L562E-DK** (Cortex-M33, TrustZone-M), construida sobre **STM32CubeL5 TF-M**: arranque seguro y actualización con **MCUboot** (doble ranura y anti-rollback). En esta variante, toda la ruta del dato sensible —adquisición de la unidad inercial (LSM6DSO) y del sensor de luz, procesado y envío por **BLE**— se ejecuta en el **Mundo Seguro**, y el Mundo No Seguro solo orquesta las operaciones a través de los *veneers* no seguros invocables (NSC). Incluye, además, actualización de firmware por BLE.

## Estructura

- `secure/` — Servicios del Mundo Seguro (IMU, ADC, BLE, botón/LED) y *veneers* NSC.
- `nonsecure/` — Capa de orquestación (bucle monitor, consola UART, LED de actividad).
- `tools/` — `ble_fw_loader.py`, cargador de firmware por BLE.

## Requisitos

STM32CubeIDE, STM32CubeProgrammer y Python con la biblioteca `bleak`.

---
Autor: Ernesto Ramos Urquiola · Tutora: Elena Romero Perales
