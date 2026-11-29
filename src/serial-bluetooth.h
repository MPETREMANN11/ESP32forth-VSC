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
 * ESP32forth Serial Bluetooth v7.0.7.21
 * Revision: 9ae74fa18335b0378a98bd8c693b468cc1265ee5
 */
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
- ESP32forth Serial Bluetooth v7.0.7.21
- Updated marc PETREMANN 24 nov 2026
- version compatible with ESP32-S3
 */

#if !defined(CONFIG_IDF_TARGET_ESP32S3)
# include "esp_bt_device.h"
# include "BluetoothSerial.h"

# define bt0 ((BluetoothSerial *) a0)
# define BT0_ENABLE_SSP bt0->enableSSP()
# define BT0_NEW (new BluetoothSerial())
# define BT0_DELETE do { delete bt0; DROP; } while (0)
# define BT0_BEGIN do { n0 = static_cast<cell_t>(bt0->begin(c2, n1)); NIPn(2); } while (0)
# define BT0_END do { bt0->end(); DROP; } while (0)
# define BT0_AVAILABLE do { n0 = bt0->available(); } while (0)
# define BT0_READ_BYTES do { n0 = bt0->readBytes(b2, n1); NIPn(2); } while (0)
# define BT0_WRITE do { n0 = bt0->write(b2, n1); NIPn(2); } while (0)
# define BT0_FLUSH do { bt0->flush(); DROP; } while (0)
# define BT0_HAS_CLIENT do { n0 = bt0->hasClient(); } while (0)
# define BT0_ENABLE_SSP_OP do { BT0_ENABLE_SSP; DROP; } while (0)
// setPin retourne void dans la nouvelle API : l'opérateur virgule marche avec void ou bool
# define BT0_SET_PIN do { n0 = (bt0->setPin(c1), -1); NIP; } while (0)
// unpairDevice et isReady n'existent plus : stubs
# define BT0_UNPAIR_DEVICE do { n0 = 0; NIP; } while (0)
# define BT0_CONNECT do { n0 = static_cast<cell_t>(bt0->connect(String(c1))); NIP; } while (0)
# define BT0_CONNECT_ADDR do { n0 = static_cast<cell_t>(bt0->connect(b1)); NIP; } while (0)
# define BT0_DISCONNECT do { n0 = static_cast<cell_t>(bt0->disconnect()); } while (0)
// connected() n'accepte plus de timeout ; on garde l'effet sur la pile (n1 consommé)
# define BT0_CONNECTED do { n0 = static_cast<cell_t>(bt0->connected()); NIP; } while (0)
# define BT0_IS_READY do { n0 = -1; NIPn(2); } while (0)
# define BT_DEV_GET_ADDR esp_bt_dev_get_address()

#else
// L'ESP32-S3 ne supporte pas le Bluetooth Classic (SPP / BluetoothSerial).
// Stubs neutres pour maintenir la compatibilite de build et de vocabulaire Forth.
# define BT0_NEW 0
# define BT0_DELETE DROP
# define BT0_BEGIN do { n0 = 0; NIPn(2); } while (0)
# define BT0_END DROP
# define BT0_AVAILABLE do { n0 = 0; } while (0)
# define BT0_READ_BYTES do { n0 = 0; NIPn(2); } while (0)
# define BT0_WRITE do { n0 = 0; NIPn(2); } while (0)
# define BT0_FLUSH DROP
# define BT0_HAS_CLIENT do { n0 = 0; } while (0)
# define BT0_ENABLE_SSP_OP DROP
# define BT0_SET_PIN do { n0 = 0; NIP; } while (0)
# define BT0_UNPAIR_DEVICE do { n0 = 0; NIP; } while (0)
# define BT0_CONNECT do { n0 = 0; NIP; } while (0)
# define BT0_CONNECT_ADDR do { n0 = 0; NIP; } while (0)
# define BT0_DISCONNECT do { n0 = 0; } while (0)
# define BT0_CONNECTED do { n0 = 0; NIP; } while (0)
# define BT0_IS_READY do { n0 = 0; NIPn(2); } while (0)
# define BT_DEV_GET_ADDR 0
#endif

#define OPTIONAL_BLUETOOTH_VOCABULARY V(bluetooth)
#define OPTIONAL_SERIAL_BLUETOOTH_SUPPORT \
  XV(internals, "serial-bluetooth-source", SERIAL_BLUETOOTH_SOURCE, \
      PUSH serial_bluetooth_source; PUSH sizeof(serial_bluetooth_source) - 1) \
  XV(bluetooth, "SerialBT.new", SERIALBT_NEW, PUSH BT0_NEW) \
  XV(bluetooth, "SerialBT.delete", SERIALBT_DELETE, BT0_DELETE) \
  XV(bluetooth, "SerialBT.begin", SERIALBT_BEGIN, BT0_BEGIN) \
  XV(bluetooth, "SerialBT.end", SERIALBT_END, BT0_END) \
  XV(bluetooth, "SerialBT.available", SERIALBT_AVAILABLE, BT0_AVAILABLE) \
  XV(bluetooth, "SerialBT.readBytes", SERIALBT_READ_BYTES, BT0_READ_BYTES) \
  XV(bluetooth, "SerialBT.write", SERIALBT_WRITE, BT0_WRITE) \
  XV(bluetooth, "SerialBT.flush", SERIALBT_FLUSH, BT0_FLUSH) \
  XV(bluetooth, "SerialBT.hasClient", SERIALBT_HAS_CLIENT, BT0_HAS_CLIENT) \
  XV(bluetooth, "SerialBT.enableSSP", SERIALBT_ENABLE_SSP, BT0_ENABLE_SSP_OP) \
  XV(bluetooth, "SerialBT.setPin", SERIALBT_SET_PIN, BT0_SET_PIN) \
  XV(bluetooth, "SerialBT.unpairDevice", SERIALBT_UNPAIR_DEVICE, BT0_UNPAIR_DEVICE) \
  XV(bluetooth, "SerialBT.connect", SERIALBT_CONNECT, BT0_CONNECT) \
  XV(bluetooth, "SerialBT.connectAddr", SERIALBT_CONNECT_ADDR, BT0_CONNECT_ADDR) \
  XV(bluetooth, "SerialBT.disconnect", SERIALBT_DISCONNECT, BT0_DISCONNECT) \
  XV(bluetooth, "SerialBT.connected", SERIALBT_CONNECTED, BT0_CONNECTED) \
  XV(bluetooth, "SerialBT.isReady", SERIALBT_IS_READY, BT0_IS_READY) \
  /* Bluetooth */ \
  YV(bluetooth, esp_bt_dev_get_address, PUSH BT_DEV_GET_ADDR)

const char serial_bluetooth_source[] = R"""(
DEFINED? bluetooth [IF]

( Lazy loaded Bluetooth Serial Terminal )
: bterm r|
vocabulary bterm  bterm definitions
also bluetooth also internals also esp
120000 getFreeHeap - 0 max relinquish ( must have 110k for bluetooth )
z" forth xx:xx:xx:xx:xx:xx" constant name
( Create unique name for device )
base @ hex getEfuseMac
<# # # char : hold # # #> name 6 + swap cmove
<# # # char : hold # # char : hold # # char : hold # # #> name c + swap cmove
base !
SerialBT.new constant bt
name 0 bt SerialBT.begin drop
." Bluetooth Serial Terminal on: " name z>s type cr
: bt-type ( a n -- ) bt SerialBT.write drop ;
: bt-key? ( -- f ) bt SerialBT.available 0<> pause ;
: bt-key ( -- ch ) begin bt-key? until 0 >r rp@ 1 bt SerialBT.readBytes drop r> ;
: bt-on  ['] bt-type is type      ['] bt-key is key      ['] bt-key? is key? ;
: bt-off ['] default-type is type ['] default-key is key ['] default-key? is key? ;
only forth definitions
bterm 500 ms bt-on
| evaluate ;

[THEN]

DEFINED? SerialBT.new [IF]
  vocabulary bluetooth   bluetooth definitions
  transfer bluetooth-builtins
  forth definitions
[ELSE]
  internals definitions
  transfer bluetooth-builtins
  forth definitions
[THEN]
)""";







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
- ESP32forth Serial Bluetooth v7.0.7.21
- Revision: 9ae74fa18335b0378a98bd8c693b468cc1265ee5
 */

