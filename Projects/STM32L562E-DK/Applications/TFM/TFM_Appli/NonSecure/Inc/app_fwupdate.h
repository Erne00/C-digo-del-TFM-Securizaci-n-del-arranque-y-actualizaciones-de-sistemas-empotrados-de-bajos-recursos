/* =========================================================================
 * @file    app_fwupdate.h
 * @brief   Menu (No Seguro) del cargador de firmware por BLE.
 *
 *          Activa el modo "cargador BLE" en el Mundo Seguro (que levanta el
 *          servicio GATT de actualizacion) y muestra por UART el progreso que
 *          el Seguro expone por veneer. El binario lo envia un host
 *          por BLE (p. ej. el script Python con bleak). Sale con 'x'.
 * ========================================================================= */
#ifndef APP_FWUPDATE_H
#define APP_FWUPDATE_H

void APP_FwUpdate_BLE(void);

#endif /* APP_FWUPDATE_H */
