//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
 
/*
- ESP32forth BLE UART (Nordic UART Service) 1.2.0 - version NimBLE
- Terminal Forth via Bluetooth Low Energy, pilotable depuis un navigateur
  (Web Bluetooth : Chrome / Edge) avec la page bleui.html
- Compatible ESP32-S3, ESP32-C3 et ESP32-WROOM (BLE uniquement)
- Bibliotheque NimBLE-Arduino 2.x (h2zero), a declarer dans platformio.ini :
    lib_deps = h2zero/NimBLE-Arduino @ ^2.1.0
 
Mots ajoutes au vocabulaire bluetooth :
  BLE.begin      ( z-nom -- f )    initialise le BLE et lance l'annonce
  BLE.available  ( -- n )          nb d'octets recus en attente
  BLE.readBytes  ( a n -- n' )     lit jusqu'a n octets recus
  BLE.write      ( a n -- n' )     envoie n octets (0 si pas de client)
  BLE.connected  ( -- f )          vrai si un navigateur est connecte
 
Les mots bleui / bleui-off sont definis dans le boot Forth du noyau.
 */
 
#include <NimBLEDevice.h>
 
// UUID du Nordic UART Service
#define NUS_SERVICE_UUID "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_RX_UUID      "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"  // navigateur -> ESP32
#define NUS_TX_UUID      "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"  // ESP32 -> navigateur
 
#ifndef BLE_UART_RX_SIZE
# define BLE_UART_RX_SIZE 2048          // tampon de reception (octets)
#endif
#ifndef BLE_UART_TX_SIZE
# define BLE_UART_TX_SIZE 4096          // tampon d'emission (octets)
#endif
 
static NimBLEServer         *ble_server = nullptr;
static NimBLECharacteristic *ble_tx     = nullptr;
static volatile bool         ble_conn   = false;
static volatile uint16_t     ble_chunk  = 20;   // MTU - 3
 
// Tampon circulaire : ecrit par la tache Bluetooth, lu par Forth
static uint8_t           ble_rx_buf[BLE_UART_RX_SIZE];
static volatile uint16_t ble_rx_head = 0;
static volatile uint16_t ble_rx_tail = 0;
 
// Tampon circulaire d'emission : ecrit par Forth, vide par la tache ble_tx_task.
// Les petits envois (echo caractere par caractere) sont ainsi regroupes en
// paquets, et un paquet refuse par la pile BLE est renvoye au lieu d'etre perdu.
static uint8_t           ble_tx_buf[BLE_UART_TX_SIZE];
static volatile uint16_t ble_tx_head = 0;
static volatile uint16_t ble_tx_tail = 0;
 
class BleUartServerCB : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer *s, NimBLEConnInfo &info) override {
    ble_conn = true;
    ble_chunk = 20;
  }
  void onDisconnect(NimBLEServer *s, NimBLEConnInfo &info, int reason) override {
    ble_conn = false;
    ble_rx_head = 0;
    ble_rx_tail = 0;
    ble_tx_tail = ble_tx_head;      // vide le tampon d'emission
    // l'annonce redemarre automatiquement (advertiseOnDisconnect)
  }
  void onMTUChange(uint16_t mtu, NimBLEConnInfo &info) override {
    if (mtu > 23) ble_chunk = (mtu - 3 > 244) ? 244 : (mtu - 3);
  }
};
 
class BleUartRxCB : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic *c, NimBLEConnInfo &info) override {
    NimBLEAttValue v = c->getValue();
    const uint8_t *p = v.data();
    size_t len = v.length();
    for (size_t i = 0; i < len; i++) {
      uint16_t next = (ble_rx_head + 1) % BLE_UART_RX_SIZE;
      if (next == ble_rx_tail) break;       // tampon plein : on perd le reste
      ble_rx_buf[ble_rx_head] = p[i];
      ble_rx_head = next;
    }
  }
};
 
// Tache d'emission : regroupe les octets en attente et les envoie par notification
static void ble_tx_task(void *arg) {
  static uint8_t pkt[244];
  for (;;) {
    uint16_t head = ble_tx_head, tail = ble_tx_tail;
    if (!ble_conn || head == tail) { vTaskDelay(pdMS_TO_TICKS(5)); continue; }
    uint16_t avail = (head + BLE_UART_TX_SIZE - tail) % BLE_UART_TX_SIZE;
    uint16_t len = avail < ble_chunk ? avail : ble_chunk;
    for (uint16_t i = 0; i < len; i++) pkt[i] = ble_tx_buf[(tail + i) % BLE_UART_TX_SIZE];
    ble_tx->setValue(pkt, len);
    if (ble_tx->notify()) {
      ble_tx_tail = (tail + len) % BLE_UART_TX_SIZE;   // envoye : on avance
    } else {
      vTaskDelay(pdMS_TO_TICKS(10));                   // pile saturee : on reessaie
    }
  }
}
 
static cell_t ble_uart_begin(const char *name) {
  if (ble_server) return -1;      // deja initialise
  NimBLEDevice::init(name);
  NimBLEDevice::setMTU(247);
  ble_server = NimBLEDevice::createServer();
  ble_server->setCallbacks(new BleUartServerCB());
  ble_server->advertiseOnDisconnect(true);
 
  NimBLEService *svc = ble_server->createService(NUS_SERVICE_UUID);
  ble_tx = svc->createCharacteristic(NUS_TX_UUID, NIMBLE_PROPERTY::NOTIFY);
  NimBLECharacteristic *rx = svc->createCharacteristic(NUS_RX_UUID,
      NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  rx->setCallbacks(new BleUartRxCB());
  ble_server->start();            // demarre les services (NimBLE 2.x)
 
  // UUID 128 bits dans l'annonce, nom dans la reponse de scan
  // (les deux ensemble depassent les 31 octets d'un paquet d'annonce)
  NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(NUS_SERVICE_UUID);
  NimBLEAdvertisementData scan;
  scan.setName(name);
  adv->setScanResponseData(scan);
  adv->enableScanResponse(true);
  adv->start();
  xTaskCreatePinnedToCore(ble_tx_task, "ble_tx", 3072, nullptr, 1, nullptr, 0);
  return -1;
}
 
static cell_t ble_uart_available() {
  return (cell_t) ((ble_rx_head + BLE_UART_RX_SIZE - ble_rx_tail) % BLE_UART_RX_SIZE);
}
 
static cell_t ble_uart_read(uint8_t *buf, cell_t n) {
  cell_t i = 0;
  while (i < n && ble_rx_tail != ble_rx_head) {
    buf[i++] = ble_rx_buf[ble_rx_tail];
    ble_rx_tail = (ble_rx_tail + 1) % BLE_UART_RX_SIZE;
  }
  return i;
}
 
static cell_t ble_uart_write(const uint8_t *buf, cell_t n) {
  if (!ble_conn || !ble_tx) return 0;
  for (cell_t i = 0; i < n; i++) {
    uint16_t next = (ble_tx_head + 1) % BLE_UART_TX_SIZE;
    while (next == ble_tx_tail) {           // tampon plein : on attend la tache
      if (!ble_conn) return i;
      delay(1);
    }
    ble_tx_buf[ble_tx_head] = buf[i];
    ble_tx_head = next;
  }
  return n;
}
 
#define OPTIONAL_BLE_UART_SUPPORT \
  XV(bluetooth, "BLE.begin", BLE_UART_BEGIN, n0 = ble_uart_begin(c0)) \
  XV(bluetooth, "BLE.available", BLE_UART_AVAILABLE, PUSH ble_uart_available()) \
  XV(bluetooth, "BLE.readBytes", BLE_UART_READ, n0 = ble_uart_read(b1, n0); NIP) \
  XV(bluetooth, "BLE.write", BLE_UART_WRITE, n0 = ble_uart_write(b1, n0); NIP) \
  XV(bluetooth, "BLE.connected", BLE_UART_CONNECTED, PUSH (ble_conn ? -1 : 0))
 