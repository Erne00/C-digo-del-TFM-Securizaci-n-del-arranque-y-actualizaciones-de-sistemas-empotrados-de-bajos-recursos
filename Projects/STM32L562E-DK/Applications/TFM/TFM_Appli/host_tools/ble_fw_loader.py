#!/usr/bin/env python3
# =============================================================================
# ble_fw_loader.py
#
# Envia una imagen de firmware (binario) por BLE al "cargador BLE" del Mundo
# Seguro de TFM_Appli (dispositivo "L562-BLE"), que la escribe en el slot
# secundario correspondiente. Equivalente por BLE al YMODEM del Loader.
#
# Protocolo (servicio GATT de actualizacion):
#   CTRL  (write)  -> START  : [0x01][image_id][size LE32]
#                     FINISH : [0x02]
#                     ABORT  : [0x03]
#   DATA  (write)  -> trozos del binario, en orden (write-with-response = fiable)
#   STAT  (notify) -> [state][err][received LE32][size LE32][image][pct]
#
#   image_id: 0 = imagen Segura     (slot secundario FLASH_AREA_2)
#             1 = imagen No Segura  (slot secundario FLASH_AREA_3)
#
# Requisitos:  Python 3.8+  y  'pip install bleak'
#
# Ejemplos:
#   python ble_fw_loader.py --image secure    --file tfm_s_sign.bin
#   python ble_fw_loader.py --image nonsecure --file tfm_ns_sign.bin --chunk 20
#
# NOTA: la transferencia por BlueNRG-MS es lenta (pocos KB/s); una imagen grande
# puede tardar varios minutos. Es lo esperado.
# =============================================================================
import argparse
import asyncio
import os
import sys
import time

try:
    from bleak import BleakScanner, BleakClient
except ImportError:
    sys.exit("Falta 'bleak'. Instala con:  pip install bleak")

# --- UUIDs del servicio de actualizacion (128-bit) ---------------------------
# (Coinciden con FWU_*_UUID de secure_ble.c, en orden estandar MSB-first.)
SVC_UUID  = "00000000-0010-11e1-9ab4-0002a5d5c51b"
CTRL_UUID = "00000000-0011-11e1-9ab4-0002a5d5c51b"
DATA_UUID = "00000000-0012-11e1-9ab4-0002a5d5c51b"
STAT_UUID = "00000000-0013-11e1-9ab4-0002a5d5c51b"

DEVICE_NAME_DEFAULT = "L562-BLE"

CMD_START  = 0x01
CMD_FINISH = 0x02
CMD_ABORT  = 0x03

STATE_TXT = {
    0: "inactivo", 1: "advertising", 2: "conectado",
    3: "recibiendo", 4: "programando", 5: "completada", 6: "ERROR",
}


def parse_status(data: bytes):
    if len(data) < 12:
        return None
    return {
        "state": data[0],
        "err": data[1],
        "received": int.from_bytes(data[2:6], "little"),
        "size": int.from_bytes(data[6:10], "little"),
        "image": data[10],
        "pct": data[11],
    }


async def run(args):
    if not os.path.isfile(args.file):
        sys.exit(f"No existe el archivo: {args.file}")

    payload = open(args.file, "rb").read()
    size = len(payload)
    image_id = 0 if args.image == "secure" else 1
    chunk = max(1, min(args.chunk, 244))  # 20 es seguro con BlueNRG-MS

    print(f"Archivo : {args.file}  ({size} bytes)")
    print(f"Imagen  : {args.image} (id={image_id})")
    print(f"Trozo   : {chunk} bytes/escritura")
    print(f"Buscando dispositivo '{args.name}'...")

    device = await BleakScanner.find_device_by_name(args.name, timeout=args.scan_timeout)
    if device is None:
        sys.exit(f"No se encontro '{args.name}'. Entra en la opcion 0 del menu "
                 f"(Actualizar firmware por BLE) para que anuncie.")

    print(f"Conectando a {device.address}...")
    async with BleakClient(device) as client:
        print("Conectado.")

        # Notificaciones de estado (opcional, informativo).
        last = {"pct": -1}

        def on_status(_handle, data: bytes):
            st = parse_status(bytes(data))
            if st and st["pct"] != last["pct"]:
                last["pct"] = st["pct"]
                print(f"  [STAT] {STATE_TXT.get(st['state'], '?')}: "
                      f"{st['received']}/{st['size']} ({st['pct']}%) err={st['err']}")

        try:
            await client.start_notify(STAT_UUID, on_status)
        except Exception:
            pass  # algunos backends no permiten notify aqui; seguimos igual

        # 1) START
        start_pkt = bytes([CMD_START, image_id]) + size.to_bytes(4, "little")
        await client.write_gatt_char(CTRL_UUID, start_pkt, response=True)
        print("START enviado. Transmitiendo datos...")

        # 2) DATA con HANDSHAKE por chunk: tras cada escritura se lee STAT y se
        #    espera a que 'received' del dispositivo avance, antes de enviar el
        #    siguiente. Asi el emisor se acompasa al receptor y no se pierde
        #    nada (el controlador BLE confirma las escrituras mucho antes de que
        #    el Mundo Seguro las procese; sin este control de flujo se desborda
        #    la cola de eventos y se pierden datos).
        async def read_received():
            data = bytes(await client.read_gatt_char(STAT_UUID))
            st = parse_status(data)
            return st["received"] if st else 0

        t0 = time.time()
        sent = 0
        for off in range(0, size, chunk):
            n = min(chunk, size - off)
            await client.write_gatt_char(DATA_UUID, payload[off:off + n], response=True)
            sent += n

            # Espera a que el dispositivo confirme la recepcion de este trozo.
            deadline = time.time() + 8.0
            while True:
                rcv = await read_received()
                if rcv >= sent:
                    break
                if time.time() > deadline:
                    print(f"\n  TIMEOUT: dispositivo en {rcv}, esperado {sent}. "
                          f"Abortando.")
                    await client.write_gatt_char(CTRL_UUID, bytes([CMD_ABORT]),
                                                 response=True)
                    return
                await asyncio.sleep(0.01)

            if (off // chunk) % 20 == 0 or sent == size:
                el = time.time() - t0
                rate = sent / el if el > 0 else 0
                pct = (sent * 100) // size
                print(f"\r  Enviado {sent}/{size} ({pct}%)  {rate:6.0f} B/s",
                      end="", flush=True)
        print()

        # 3) FINISH
        await client.write_gatt_char(CTRL_UUID, bytes([CMD_FINISH]), response=True)
        print("FINISH enviado.")

        # Leer estado final
        await asyncio.sleep(0.5)
        try:
            st = parse_status(bytes(await client.read_gatt_char(STAT_UUID)))
            if st:
                print(f"Estado final: {STATE_TXT.get(st['state'],'?')} "
                      f"({st['received']}/{st['size']}) err={st['err']}")
                if st["state"] == 5:
                    print("OK: imagen recibida completa por el dispositivo.")
                elif st["state"] == 6:
                    print("ERROR en el dispositivo (revisa err).")
        except Exception:
            pass

        try:
            await client.stop_notify(STAT_UUID)
        except Exception:
            pass

    print("Hecho. Reinicia la placa para que MCUboot instale la imagen")


def main():
    ap = argparse.ArgumentParser(description="Cargador de firmware por BLE para TFM_Appli (L562-BLE).")
    ap.add_argument("--file", required=True, help="Ruta del binario a enviar (.bin firmado).")
    ap.add_argument("--image", choices=["secure", "nonsecure"], required=True,
                    help="Imagen destino: secure (FLASH_AREA_2) o nonsecure (FLASH_AREA_3).")
    ap.add_argument("--name", default=DEVICE_NAME_DEFAULT, help="Nombre BLE del dispositivo.")
    ap.add_argument("--chunk", type=int, default=20, help="Bytes por escritura DATA (def. 20).")
    ap.add_argument("--no-response", action="store_true",
                    help="Usar Write-Without-Response (mas rapido, menos fiable).")
    ap.add_argument("--scan-timeout", type=float, default=15.0, help="Timeout de busqueda (s).")
    args = ap.parse_args()
    asyncio.run(run(args))


if __name__ == "__main__":
    main()
