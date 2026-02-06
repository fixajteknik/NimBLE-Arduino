/**
 * FixajSaat Secure BLE Server Demo
 *
 * - BOOT0 (GPIO0) uzun basma (5sn) ile reklam (advertising) başlar.
 * - Reklam 60sn içinde bağlantı gelmezse kapanır.
 * - Bağlantı geldiğinde reklam durur.
 * - Sabit bir passkey ile eşleşme yapılır ve bonding etkin olduğu için
 *   sonraki bağlantılarda şifre istenmez.
 *
 * Not: nRF Connect cihaz listesinde "FixajSaat" olarak görünür.
 */

#include <Arduino.h>
#include <NimBLEDevice.h>

namespace {
constexpr uint8_t  kBootPin          = 0;       // BOOT0/GPIO0
constexpr uint32_t kHoldMs           = 5000;    // 5sn basılı tutma
constexpr uint32_t kAdvTimeoutMs     = 60000;   // 60sn reklam süresi
constexpr uint32_t kPasskey          = 123456;  // Sabit şifre
constexpr char     kDeviceName[]     = "FixajSaat";
constexpr char     kManufacturer[]   = "Fixaj";
constexpr char     kModelNumber[]    = "FS-01";
}

static NimBLEServer*      gServer      = nullptr;
static NimBLEAdvertising* gAdvertising = nullptr;
static bool               gAdvActive   = false;
static uint32_t           gAdvStartMs  = 0;
static uint32_t           gPressStart  = 0;
static bool               gLongHandled = false;

class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* server, NimBLEConnInfo& connInfo) override {
        Serial.printf("Baglanti kuruldu: %s\n", connInfo.getAddress().toString().c_str());
        if (gAdvActive && gAdvertising) {
            gAdvertising->stop();
            gAdvActive = false;
        }
        NimBLEDevice::startSecurity(connInfo.getConnHandle());
    }

    void onDisconnect(NimBLEServer* server, NimBLEConnInfo& connInfo, int reason) override {
        Serial.printf("Baglanti kesildi (sebep: %d). Yeniden reklam icin butona basiniz.\n", reason);
    }

    uint32_t onPassKeyDisplay() override {
        Serial.printf("Passkey: %06" PRIu32 "\n", kPasskey);
        return kPasskey;
    }

    void onAuthenticationComplete(NimBLEConnInfo& connInfo) override {
        if (!connInfo.isEncrypted()) {
            Serial.println("Sifreleme basarisiz - baglanti kesiliyor.");
            NimBLEDevice::getServer()->disconnect(connInfo.getConnHandle());
            return;
        }

        Serial.printf("Guvenli baglanti: %s (bonded: %s)\n",
                      connInfo.getAddress().toString().c_str(),
                      connInfo.isBonded() ? "evet" : "hayir");
    }
} gServerCallbacks;

void startAdvertising() {
    if (gAdvActive || !gAdvertising) {
        return;
    }

    Serial.println("Reklam basladi (60sn sure)." );
    gAdvertising->start();
    gAdvActive  = true;
    gAdvStartMs = millis();
}

void setup() {
    Serial.begin(115200);
    Serial.println("FixajSaat BLE baslatiliyor...");

    pinMode(kBootPin, INPUT_PULLUP);

    NimBLEDevice::init(kDeviceName);
    NimBLEDevice::setPower(3);
    NimBLEDevice::setSecurityAuth(true, true, false); // bonding, MITM
    NimBLEDevice::setSecurityPasskey(kPasskey);
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);

    gServer = NimBLEDevice::createServer();
    gServer->setCallbacks(&gServerCallbacks);

    NimBLEService* deviceInfo = gServer->createService(NimBLEUUID((uint16_t)0x180A));
    NimBLECharacteristic* manufacturer =
        deviceInfo->createCharacteristic(NimBLEUUID((uint16_t)0x2A29), NIMBLE_PROPERTY::READ);
    manufacturer->setValue(kManufacturer);

    NimBLECharacteristic* model =
        deviceInfo->createCharacteristic(NimBLEUUID((uint16_t)0x2A24), NIMBLE_PROPERTY::READ);
    model->setValue(kModelNumber);
    deviceInfo->start();

    NimBLEService* battery = gServer->createService(NimBLEUUID((uint16_t)0x180F));
    NimBLECharacteristic* batteryLevel =
        battery->createCharacteristic(NimBLEUUID((uint16_t)0x2A19),
                                      NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC);
    uint8_t level = 95;
    batteryLevel->setValue(&level, 1);
    battery->start();

    gAdvertising = NimBLEDevice::getAdvertising();
    gAdvertising->setName(kDeviceName);
    gAdvertising->addServiceUUID(deviceInfo->getUUID());
    gAdvertising->addServiceUUID(battery->getUUID());
    gAdvertising->setScanResponse(true);
}

void loop() {
    const bool pressed = digitalRead(kBootPin) == LOW;

    if (pressed) {
        if (gPressStart == 0) {
            gPressStart = millis();
        }

        if (!gLongHandled && millis() - gPressStart >= kHoldMs) {
            startAdvertising();
            gLongHandled = true;
        }
    } else {
        gPressStart  = 0;
        gLongHandled = false;
    }

    if (gAdvActive && millis() - gAdvStartMs >= kAdvTimeoutMs) {
        Serial.println("60sn doldu, reklam durduruldu.");
        gAdvertising->stop();
        gAdvActive = false;
    }

    delay(10);
}
