#include <Arduino.h>
#include <BLE2902.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>

static const char* SERVICE_UUID = "00001910-0000-1000-8000-00805f9b34fb";
static const char* RING_CHAR_PRIMARY_UUID = "00002b10-0000-1000-8000-00805f9b34fb";
static const char* RING_CHAR_SECONDARY_UUID = "00002b11-0000-1000-8000-00805f9b34fb";
static const char* DEVICE_NAME = "BlueTag-000001";

static const int BUZZER_PIN_PRIMARY = 2;
static const int BUZZER_PIN_SECONDARY = -1;
static const int BUZZER_LEDC_CHANNEL = 0;
static const int BUZZER_LEDC_RES_BITS = 8;
static const int BUZZER_FREQ_HZ = 3200;
static const int BUZZER_FREQ_ALT_HZ = 4200;
static const int BUZZER_DUTY_ON = 255;
// Most ready-made buzzer modules in this project are active buzzers.
// Drive pin HIGH/LOW directly for maximum loudness.
static const bool USE_ACTIVE_BUZZER = true;
// This module is active-low on this wiring:
// LOW = sound, HIGH = silent.
static const bool BUZZER_ACTIVE_LOW = true;
bool gBuzzerAttached = false;

enum RingMode : uint8_t {
  RING_OFF = 0,
  RING_SLOW = 1,
  RING_FAST = 2,
};

struct RingState {
  RingMode mode = RING_OFF;
  bool toneOn = false;
  uint32_t toneNextToggleAtMs = 0;
  uint32_t toneNextHopAtMs = 0;
  bool useAltFreq = false;
};

RingState gRing;
BLECharacteristic* gPrimaryChar = nullptr;
BLECharacteristic* gSecondaryChar = nullptr;
bool gCentralConnected = false;
void setBuzzer(bool on) {
  if (USE_ACTIVE_BUZZER) {
    pinMode(BUZZER_PIN_PRIMARY, OUTPUT);
    const int onLevel = BUZZER_ACTIVE_LOW ? LOW : HIGH;
    const int offLevel = BUZZER_ACTIVE_LOW ? HIGH : LOW;
    digitalWrite(BUZZER_PIN_PRIMARY, on ? onLevel : offLevel);
    return;
  }

  if (on) {
    if (!gBuzzerAttached) {
      pinMode(BUZZER_PIN_PRIMARY, OUTPUT);
      ledcAttachPin(BUZZER_PIN_PRIMARY, BUZZER_LEDC_CHANNEL);
      gBuzzerAttached = true;
    }
    ledcWriteTone(BUZZER_LEDC_CHANNEL, BUZZER_FREQ_HZ);
    ledcWrite(BUZZER_LEDC_CHANNEL, BUZZER_DUTY_ON);
    return;
  }

  if (gBuzzerAttached) {
    ledcWrite(BUZZER_LEDC_CHANNEL, 0);
    ledcDetachPin(BUZZER_PIN_PRIMARY);
    gBuzzerAttached = false;
  }
  // Hi-Z off: prevents constant buzz on boards with inverted buzzer circuits.
  pinMode(BUZZER_PIN_PRIMARY, INPUT);
}

void applyMode(RingMode mode) {
  if (mode == gRing.mode) {
    return;
  }

  gRing.mode = mode;
  gRing.toneOn = false;
  gRing.toneNextToggleAtMs = 0;
  gRing.toneNextHopAtMs = 0;
  gRing.useAltFreq = false;

  if (mode == RING_OFF) {
    setBuzzer(false);
  } else {
    // Start pattern immediately; cadence continues locally on device
    // and is not tied to BLE packet timing.
    setBuzzer(true);
    gRing.toneOn = true;
    const uint32_t onMs = (mode == RING_FAST) ? 20 : 100;
    gRing.toneNextToggleAtMs = millis() + onMs;
    gRing.toneNextHopAtMs = millis() + 70;
  }

  Serial.printf("[RING] mode=%u\n", static_cast<uint8_t>(mode));
}

void updateRingPattern() {
  if (gRing.mode == RING_OFF) return;

  const uint32_t now = millis();
  if (now >= gRing.toneNextToggleAtMs) {
    gRing.toneOn = !gRing.toneOn;
    setBuzzer(gRing.toneOn);

    // Near-continuous cadence.
    const uint32_t onMs = (gRing.mode == RING_FAST) ? 20 : 100;
    const uint32_t offMs = (gRing.mode == RING_FAST) ? 20 : 140;
    gRing.toneNextToggleAtMs = now + (gRing.toneOn ? onMs : offMs);

    if (gRing.toneOn) {
      gRing.toneNextHopAtMs = now + 70;
    }
  }
  if (!USE_ACTIVE_BUZZER && gRing.toneOn && now >= gRing.toneNextHopAtMs) {
    gRing.useAltFreq = !gRing.useAltFreq;
    ledcWriteTone(BUZZER_LEDC_CHANNEL, gRing.useAltFreq ? BUZZER_FREQ_ALT_HZ : BUZZER_FREQ_HZ);
    gRing.toneNextHopAtMs = now + 70;
  }
}

class RingCharacteristicCallbacks : public BLECharacteristicCallbacks {
 public:
  void onWrite(BLECharacteristic* characteristic) override {
    std::string value = characteristic->getValue();
    if (value.empty()) {
      Serial.println("[RING] write empty payload, ignored");
      return;
    }

    uint8_t modeByte = static_cast<uint8_t>(value[0]);
    if (modeByte > 2) {
      // Also accept ASCII '0'/'1'/'2' for easier manual tests in BLE tools.
      if (value[0] == '0' || value[0] == '1' || value[0] == '2') {
        modeByte = static_cast<uint8_t>(value[0] - '0');
      } else {
        Serial.printf("[RING] unsupported payload byte=0x%02X\n", static_cast<uint8_t>(value[0]));
        return;
      }
    }

    applyMode(static_cast<RingMode>(modeByte));

    // Mirror latest mode to both characteristics so clients can read/subscribe.
    uint8_t currentMode = static_cast<uint8_t>(gRing.mode);
    if (gPrimaryChar != nullptr) {
      gPrimaryChar->setValue(&currentMode, 1);
      gPrimaryChar->notify();
    }
    if (gSecondaryChar != nullptr) {
      gSecondaryChar->setValue(&currentMode, 1);
      gSecondaryChar->notify();
    }
  }
};

class ServerCallbacks : public BLEServerCallbacks {
 public:
  void onConnect(BLEServer* server) override {
    (void)server;
    gCentralConnected = true;
    Serial.println("[BLE] Central connected");
  }

  void onDisconnect(BLEServer* server) override {
    (void)server;
    gCentralConnected = false;
    applyMode(RING_OFF);
    Serial.println("[BLE] Central disconnected -> restart advertising");
    BLEDevice::startAdvertising();
  }
};

void setup() {
  Serial.begin(115200);
  delay(300);

  ledcSetup(BUZZER_LEDC_CHANNEL, BUZZER_FREQ_HZ, BUZZER_LEDC_RES_BITS);
  pinMode(BUZZER_PIN_PRIMARY, INPUT);
  if (BUZZER_PIN_SECONDARY >= 0) {
    pinMode(BUZZER_PIN_SECONDARY, OUTPUT);
    ledcAttachPin(BUZZER_PIN_SECONDARY, BUZZER_LEDC_CHANNEL);
  }
  setBuzzer(false);
  applyMode(RING_OFF);

  BLEDevice::init(DEVICE_NAME);
  BLEServer* server = BLEDevice::createServer();
  server->setCallbacks(new ServerCallbacks());
  BLEService* service = server->createService(SERVICE_UUID);

  auto* callbacks = new RingCharacteristicCallbacks();

  gPrimaryChar = service->createCharacteristic(
      RING_CHAR_PRIMARY_UUID,
      BLECharacteristic::PROPERTY_READ |
          BLECharacteristic::PROPERTY_WRITE |
          BLECharacteristic::PROPERTY_WRITE_NR |
          BLECharacteristic::PROPERTY_NOTIFY);
  gPrimaryChar->addDescriptor(new BLE2902());
  gPrimaryChar->setCallbacks(callbacks);

  gSecondaryChar = service->createCharacteristic(
      RING_CHAR_SECONDARY_UUID,
      BLECharacteristic::PROPERTY_READ |
          BLECharacteristic::PROPERTY_WRITE |
          BLECharacteristic::PROPERTY_WRITE_NR |
          BLECharacteristic::PROPERTY_NOTIFY);
  gSecondaryChar->addDescriptor(new BLE2902());
  gSecondaryChar->setCallbacks(callbacks);

  uint8_t initialMode = 0;
  gPrimaryChar->setValue(&initialMode, 1);
  gSecondaryChar->setValue(&initialMode, 1);

  service->start();

  BLEAdvertising* advertising = BLEDevice::getAdvertising();
  advertising->addServiceUUID(SERVICE_UUID);
  advertising->setScanResponse(true);
  advertising->setMinPreferred(0x06);
  advertising->setMinPreferred(0x12);
  BLEDevice::startAdvertising();

  Serial.println("[BLE] Advertising started");
  Serial.printf("[BLE] service=%s\n", SERVICE_UUID);
  Serial.printf("[BLE] chars=%s, %s\n", RING_CHAR_PRIMARY_UUID, RING_CHAR_SECONDARY_UUID);
  Serial.printf("[BUZZER] pins=%d,%d freq=%dHz\n", BUZZER_PIN_PRIMARY, BUZZER_PIN_SECONDARY, BUZZER_FREQ_HZ);
}

void loop() {
  updateRingPattern();
  delay(5);
}
