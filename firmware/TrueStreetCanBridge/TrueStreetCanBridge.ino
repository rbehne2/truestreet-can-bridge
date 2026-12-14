/* SPDX-License-Identifier: MIT */
/*
  True Street CAN bridge  (version 2: phone-configurable)
  Board:  Waveshare ESP32-S3-RS485-CAN
  Job:    Listen to an ECU's CAN bus and pass the channels True Street needs to the phone over
          Bluetooth Low Energy.

  The adapter never sends anything onto the CAN bus. It only acknowledges frames (which a
  normal CAN node must do so the ECU does not report errors).

  CAN pins on this board (Waveshare documentation): TX = GPIO15, RX = GPIO16.

  DATA characteristic (notify): each notification holds 1 or 2 records of 10 bytes:
      [ID high][ID low][8 data bytes]
  ID 0x0001 is a heartbeat from this adapter:
      data[0] = 1 if CAN frames were heard in the last second, else 0
      data[1] = current bit-rate code      data[2] = 29-bit frames heard last second (max 255)
      data[3] = 1 if scan-everything mode is on

  CONFIG characteristic (write): the phone sets the adapter up each time it connects.
      01 cc          bit rate: 0 = 1 Mbit, 1 = 800 k, 2 = 500 k, 3 = 250 k, 4 = 125 k
      02             clear the wanted-ID list and turn scan mode off
      03 hi lo t     forward CAN ID hi:lo, at most once every t*10 milliseconds
      04             scan mode: forward EVERY 11-bit ID (each at most 4 times a second)
      05             back to the Haltech list at 1 Mbit (the power-on default)
  With no phone configuration the adapter behaves exactly like version 1 (Haltech, 1 Mbit).
*/

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#if ESP_ARDUINO_VERSION_MAJOR < 3
#include <BLE2902.h>          // older ESP32 board packages need this for notifications
#endif
#include "driver/twai.h"

// ---- Settings ------------------------------------------------------------------------
#define CAN_TX_PIN GPIO_NUM_15
#define CAN_RX_PIN GPIO_NUM_16

static const char* BLE_NAME     = "TrueStreet CAN";
static const char* SERVICE_UUID = "7a0c1f10-5b3e-4d6a-9c11-0e5a7b2d4c01";
static const char* DATA_UUID    = "7a0c1f11-5b3e-4d6a-9c11-0e5a7b2d4c01";
static const char* CONFIG_UUID  = "7a0c1f12-5b3e-4d6a-9c11-0e5a7b2d4c01";

// Haltech broadcast IDs (power-on default), and the fastest each is forwarded (milliseconds).
struct Wanted { uint16_t id; uint16_t minMs; };
static const Wanted HALTECH[] = {
  {0x360, 40}, {0x362, 40}, {0x370, 50}, {0x372, 100}, {0x3E0, 200}, {0x470, 100}, {0x471, 40}
};
static const int N_HALTECH = sizeof(HALTECH) / sizeof(HALTECH[0]);

#define MAX_SLOTS 64
#define SNIFF_MIN_MS 250

// ---- State ---------------------------------------------------------------------------
struct Slot { uint16_t id; uint16_t minMs; uint8_t data[8]; bool fresh; uint32_t lastSentMs; };
static Slot slots[MAX_SLOTS];
static int nSlots = 0;
static bool sniffAll = false;
static uint8_t bitrateCode = 0;
static bool canInstalled = false;

static BLECharacteristic* dataChar = nullptr;
static volatile bool phoneConnected = false;
static uint32_t lastCanMs = 0;
static uint32_t lastHeartbeatMs = 0;
static uint32_t lastSecondMs = 0;
static uint32_t extThisSecond = 0, extLastSecond = 0;

// Commands from the phone are queued here by the BLE task and run from loop().
#define CMD_Q 24
static uint8_t cmdBuf[CMD_Q][8];
static uint8_t cmdLen[CMD_Q];
static volatile uint8_t cmdHead = 0, cmdTail = 0;

static void addSlot(uint16_t id, uint16_t minMs) {
  for (int i = 0; i < nSlots; i++) if (slots[i].id == id) { slots[i].minMs = minMs; return; }
  if (nSlots >= MAX_SLOTS) return;
  memset(&slots[nSlots], 0, sizeof(Slot));
  slots[nSlots].id = id;
  slots[nSlots].minMs = minMs;
  nSlots++;
}

static void loadHaltechDefaults() {
  nSlots = 0;
  sniffAll = false;
  for (int i = 0; i < N_HALTECH; i++) addSlot(HALTECH[i].id, HALTECH[i].minMs);
}

static void setupCan(uint8_t code) {
  if (canInstalled) { twai_stop(); twai_driver_uninstall(); canInstalled = false; }
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(CAN_TX_PIN, CAN_RX_PIN, TWAI_MODE_NORMAL);
  g.rx_queue_len = 128;
  g.tx_queue_len = 1;
  twai_timing_config_t t;
  switch (code) {
    case 1:  t = TWAI_TIMING_CONFIG_800KBITS(); break;
    case 2:  t = TWAI_TIMING_CONFIG_500KBITS(); break;
    case 3:  t = TWAI_TIMING_CONFIG_250KBITS(); break;
    case 4:  t = TWAI_TIMING_CONFIG_125KBITS(); break;
    default: t = TWAI_TIMING_CONFIG_1MBITS();   code = 0; break;
  }
  bitrateCode = code;
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  if (twai_driver_install(&g, &t, &f) != ESP_OK) { if (Serial) Serial.println("CAN driver install failed"); return; }
  canInstalled = true;
  if (twai_start() != ESP_OK) { if (Serial) Serial.println("CAN start failed"); }
}

static void runCommand(const uint8_t* c, uint8_t len) {
  if (len < 1) return;
  switch (c[0]) {
    case 0x01: if (len >= 2) setupCan(c[1]); break;
    case 0x02: nSlots = 0; sniffAll = false; break;
    case 0x03: if (len >= 4) addSlot(((uint16_t)c[1] << 8) | c[2], (uint16_t)c[3] * 10); break;
    case 0x04: sniffAll = true; break;
    case 0x05: loadHaltechDefaults(); setupCan(0); break;
    default: break;
  }
}

class ServerCb : public BLEServerCallbacks {
  void onConnect(BLEServer*) override { phoneConnected = true; }
  void onDisconnect(BLEServer*) override {
    phoneConnected = false;
    BLEDevice::startAdvertising();   // be findable again right away
  }
};

class ConfigCb : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c) override {
    auto v = c->getValue();
    size_t len = v.length();
    if (len == 0 || len > 8) return;
    uint8_t next = (cmdHead + 1) % CMD_Q;
    if (next == cmdTail) return;              // queue full: drop
    memcpy(cmdBuf[cmdHead], (const uint8_t*)v.c_str(), len);
    cmdLen[cmdHead] = (uint8_t)len;
    cmdHead = next;
  }
};

static void sendRecords(const uint8_t* buf, size_t len) {
  dataChar->setValue((uint8_t*)buf, len);
  dataChar->notify();
}

static void setupBle() {
  BLEDevice::init(BLE_NAME);
  BLEServer* server = BLEDevice::createServer();
  server->setCallbacks(new ServerCb());
  BLEService* svc = server->createService(SERVICE_UUID);
  dataChar = svc->createCharacteristic(DATA_UUID, BLECharacteristic::PROPERTY_NOTIFY);
#if ESP_ARDUINO_VERSION_MAJOR < 3
  dataChar->addDescriptor(new BLE2902());
#endif
  BLECharacteristic* cfg = svc->createCharacteristic(CONFIG_UUID, BLECharacteristic::PROPERTY_WRITE);
  cfg->setCallbacks(new ConfigCb());
  svc->start();
  BLEAdvertising* adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(SERVICE_UUID);
  adv->setScanResponse(true);
  BLEDevice::startAdvertising();
}

void setup() {
  Serial.begin(115200);
  loadHaltechDefaults();
  setupCan(0);
  setupBle();
}

void loop() {
  uint32_t now = millis();

  // 0) Run any setup commands the phone sent.
  while (cmdTail != cmdHead) {
    runCommand(cmdBuf[cmdTail], cmdLen[cmdTail]);
    cmdTail = (cmdTail + 1) % CMD_Q;
  }

  // 1) Read every waiting CAN frame; keep the newest copy of the IDs we forward.
  twai_message_t msg;
  while (twai_receive(&msg, 0) == ESP_OK) {
    lastCanMs = now;
    if (msg.extd) { extThisSecond++; continue; }
    if (msg.rtr) continue;
    int found = -1;
    for (int i = 0; i < nSlots; i++) if (slots[i].id == msg.identifier) { found = i; break; }
    if (found < 0 && sniffAll && nSlots < MAX_SLOTS) {
      addSlot((uint16_t)msg.identifier, SNIFF_MIN_MS);
      found = nSlots - 1;
    }
    if (found < 0) continue;
    if (!sniffAll && msg.data_length_code < 8) continue;
    memset(slots[found].data, 0, 8);
    memcpy(slots[found].data, msg.data, msg.data_length_code > 8 ? 8 : msg.data_length_code);
    slots[found].fresh = true;
  }

  if (now - lastSecondMs >= 1000) {
    lastSecondMs = now;
    extLastSecond = extThisSecond > 255 ? 255 : extThisSecond;
    extThisSecond = 0;
  }

  // 2) Send fresh values to the phone (at most 2 records per notification = 20 bytes).
  if (phoneConnected) {
    uint8_t buf[20];
    size_t n = 0;
    for (int i = 0; i < nSlots; i++) {
      if (slots[i].fresh && (now - slots[i].lastSentMs) >= slots[i].minMs) {
        buf[n * 10]     = slots[i].id >> 8;
        buf[n * 10 + 1] = slots[i].id & 0xFF;
        memcpy(&buf[n * 10 + 2], slots[i].data, 8);
        slots[i].fresh = false;
        slots[i].lastSentMs = now;
        n++;
        if (n == 2) { sendRecords(buf, 20); n = 0; delay(2); }
      }
    }
    if (n > 0) sendRecords(buf, n * 10);

    // Heartbeat twice a second.
    if (now - lastHeartbeatMs >= 500) {
      lastHeartbeatMs = now;
      uint8_t hb[10] = {0x00, 0x01, 0, 0, 0, 0, 0, 0, 0, 0};
      hb[2] = (lastCanMs != 0 && (now - lastCanMs) < 1000) ? 1 : 0;
      hb[3] = bitrateCode;
      hb[4] = (uint8_t)extLastSecond;
      hb[5] = sniffAll ? 1 : 0;
      sendRecords(hb, 10);
    }
  }

  // 3) Recover if the CAN controller went bus-off (for example a wiring glitch).
  twai_status_info_t st;
  if (canInstalled && twai_get_status_info(&st) == ESP_OK) {
    if (st.state == TWAI_STATE_BUS_OFF) twai_initiate_recovery();
    else if (st.state == TWAI_STATE_STOPPED) twai_start();
  }

  delay(1);
}
