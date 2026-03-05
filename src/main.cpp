#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEClient.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>

// ─── BLE UUIDs (Xiaoxiang / JBD BMS) ───────────────────────────────────────
#define JBD_SERVICE_UUID  "0000ff00-0000-1000-8000-00805f9b34fb"
#define JBD_CHAR_RX_UUID  "0000ff01-0000-1000-8000-00805f9b34fb"  // BMS→ESP32 notify
#define JBD_CHAR_TX_UUID  "0000ff02-0000-1000-8000-00805f9b34fb"  // ESP32→BMS write

// ─── CONFIGURE: set your BMS advertised name (partial match works) ──────────
#define BMS_DEVICE_NAME   "***REMOVED***"       // e.g. "JBD-SP04S034", "xiaoxiang"

// ─── Poll interval ──────────────────────────────────────────────────────────
#define POLL_INTERVAL_MS  5000

// ─── JBD request frames ─────────────────────────────────────────────────────
static const uint8_t CMD_BASIC_INFO[] = {0xDD, 0xA5, 0x03, 0x00, 0xFF, 0xFD, 0x77};
static const uint8_t CMD_CELL_VOLT[]  = {0xDD, 0xA5, 0x04, 0x00, 0xFF, 0xFC, 0x77};

// ─── Data structs ────────────────────────────────────────────────────────────
struct BasicInfo {
    float    totalVoltage_V;
    float    current_A;           // negative = discharging
    float    remainCapacity_Ah;
    float    nominalCapacity_Ah;
    uint16_t cycleCount;
    uint8_t  stateOfCharge_pct;
    uint8_t  numCells;
    uint8_t  numNTC;
    float    temperature_C[8];
    uint16_t protectionStatus;    // bitmask – see JBD protocol doc
    uint8_t  fetStatus;           // bit0=chargeFET, bit1=dischargeFET
    bool     valid = false;
};

struct CellData {
    uint8_t  cellCount = 0;
    uint16_t cellVoltage_mV[32];
    bool     valid = false;
};

struct BMSData {
    BasicInfo basic;
    CellData  cells;
} bmsData;

// ─── BLE state ───────────────────────────────────────────────────────────────
static BLEClient*               bleClient    = nullptr;
static BLERemoteCharacteristic* charTX       = nullptr;
static BLEAdvertisedDevice*     targetDevice = nullptr;
static bool deviceFound = false;
static bool connected   = false;

// ─── Reassembly buffer (responses may arrive in multiple packets) ─────────────
static uint8_t  rxBuf[256];
static uint16_t rxLen = 0;

// ─── Forward declarations ────────────────────────────────────────────────────
void parseBasicInfo(const uint8_t* buf, uint16_t len);
void parseCellVoltages(const uint8_t* buf, uint16_t len);
void printBMSData();
bool connectToBMS();

// ─── BLE notification callback ───────────────────────────────────────────────
void notifyCallback(BLERemoteCharacteristic*, uint8_t* pData, size_t length, bool) {
    Serial.printf("[RX] %d bytes received\n", length);

    if (rxLen + length >= sizeof(rxBuf)) {
        Serial.println("[RX] Buffer overflow – resetting");
        rxLen = 0;
    }
    memcpy(rxBuf + rxLen, pData, length);
    rxLen += length;

    // Wait for complete frame: must end with 0x77
    if (rxBuf[rxLen - 1] != 0x77) {
        Serial.println("[RX] Frame incomplete, waiting for more data...");
        return;
    }
    if (rxBuf[0] != 0xDD) {
        Serial.println("[RX] Bad frame header – discarding");
        rxLen = 0;
        return;
    }

    uint8_t cmd = rxBuf[1];
    Serial.printf("[RX] Complete frame: cmd=0x%02X  len=%d\n", cmd, rxLen);

    if      (cmd == 0x03) parseBasicInfo(rxBuf, rxLen);
    else if (cmd == 0x04) { parseCellVoltages(rxBuf, rxLen); printBMSData(); }
    else    Serial.printf("[RX] Unknown command 0x%02X – ignoring\n", cmd);

    rxLen = 0;
}

// ─── BLE scan callback ───────────────────────────────────────────────────────
class ScanCallbacks : public BLEAdvertisedDeviceCallbacks {
    void onResult(BLEAdvertisedDevice dev) override {
        Serial.printf("[SCAN] Found: %s\n", dev.toString().c_str());
        if (dev.getName().indexOf(BMS_DEVICE_NAME) != -1) {
            Serial.printf("[SCAN] >> Target BMS found: %s\n", dev.getName().c_str());
            BLEDevice::getScan()->stop();
            targetDevice = new BLEAdvertisedDevice(dev);
            deviceFound  = true;
        }
    }
};

// ─── Connect & subscribe ─────────────────────────────────────────────────────
bool connectToBMS() {
    Serial.println("[BLE] Creating client and connecting...");
    bleClient = BLEDevice::createClient();

    if (!bleClient->connect(targetDevice)) {
        Serial.println("[BLE] Connection FAILED");
        return false;
    }
    Serial.printf("[BLE] Connected to %s\n", targetDevice->getName().c_str());

    BLERemoteService* svc = bleClient->getService(JBD_SERVICE_UUID);
    if (!svc) {
        Serial.println("[BLE] JBD service not found!");
        bleClient->disconnect();
        return false;
    }
    Serial.println("[BLE] JBD service found (0xFF00)");

    // RX characteristic – subscribe for notifications (BMS → ESP32)
    BLERemoteCharacteristic* charRX = svc->getCharacteristic(JBD_CHAR_RX_UUID);
    if (!charRX) { Serial.println("[BLE] RX char not found!"); bleClient->disconnect(); return false; }
    if (charRX->canNotify()) {
        charRX->registerForNotify(notifyCallback);
        Serial.println("[BLE] Subscribed to RX notifications (0xFF01)");
    } else {
        Serial.println("[BLE] WARNING: RX char cannot notify");
    }

    // TX characteristic – for writing commands (ESP32 → BMS)
    charTX = svc->getCharacteristic(JBD_CHAR_TX_UUID);
    if (!charTX) { Serial.println("[BLE] TX char not found!"); bleClient->disconnect(); return false; }
    Serial.println("[BLE] TX characteristic ready (0xFF02)");

    connected = true;
    return true;
}

// ─── Parse Basic Info (cmd 0x03) ─────────────────────────────────────────────
// Frame layout after header DD 03 <status> <len>:
//  [0-1]  total voltage   (×10mV)
//  [2-3]  current         (×10mA, signed)
//  [4-5]  remain cap      (×10mAh)
//  [6-7]  nominal cap     (×10mAh)
//  [8-9]  cycle count
//  [16-17] protection status
//  [19]   SOC %
//  [20]   FET status
//  [21]   num cells
//  [22]   num NTC
//  [23…]  NTC temps       (×0.1 K, subtract 273.1 for °C)
void parseBasicInfo(const uint8_t* buf, uint16_t) {
    if (buf[2] != 0x00) { Serial.printf("[PARSE] Error status 0x%02X\n", buf[2]); return; }
    const uint8_t* d = buf + 4;  // skip DD cmd status len
    uint8_t dataLen  = buf[3];
    if (dataLen < 23) { Serial.println("[PARSE] Basic info too short"); return; }

    BasicInfo& b         = bmsData.basic;
    b.totalVoltage_V     = ((d[0] << 8) | d[1]) * 0.01f;
    b.current_A          = (int16_t)((d[2] << 8) | d[3]) * 0.01f;
    b.remainCapacity_Ah  = ((d[4] << 8) | d[5]) * 0.01f;
    b.nominalCapacity_Ah = ((d[6] << 8) | d[7]) * 0.01f;
    b.cycleCount         = (d[8] << 8)  | d[9];
    b.protectionStatus   = (d[16] << 8) | d[17];
    b.stateOfCharge_pct  = d[19];
    b.fetStatus          = d[20];
    b.numCells           = d[21];
    b.numNTC             = d[22];

    for (uint8_t i = 0; i < b.numNTC && i < 8; i++) {
        uint16_t raw       = (d[23 + i * 2] << 8) | d[24 + i * 2];
        b.temperature_C[i] = (raw - 2731) * 0.1f;
    }
    b.valid = true;
    Serial.printf("[PARSE] Basic OK: %.2fV  %.2fA  SOC=%d%%  Cells=%d\n",
                  b.totalVoltage_V, b.current_A, b.stateOfCharge_pct, b.numCells);
}

// ─── Parse Cell Voltages (cmd 0x04) ──────────────────────────────────────────
void parseCellVoltages(const uint8_t* buf, uint16_t) {
    if (buf[2] != 0x00) { Serial.printf("[PARSE] Cell error status 0x%02X\n", buf[2]); return; }
    uint8_t dataLen      = buf[3];
    const uint8_t* d     = buf + 4;
    CellData& c          = bmsData.cells;
    c.cellCount          = dataLen / 2;
    for (uint8_t i = 0; i < c.cellCount && i < 32; i++)
        c.cellVoltage_mV[i] = (d[i * 2] << 8) | d[i * 2 + 1];
    c.valid = true;
    Serial.printf("[PARSE] Cell voltages OK: %d cells\n", c.cellCount);
}

// ─── Pretty-print everything ─────────────────────────────────────────────────
void printBMSData() {
    Serial.println("\n========== BMS DATA ==========");
    if (bmsData.basic.valid) {
        BasicInfo& b = bmsData.basic;
        Serial.printf("  Pack voltage  : %.2f V\n",   b.totalVoltage_V);
        Serial.printf("  Current       : %.2f A  (%s)\n", b.current_A,
                      b.current_A < 0 ? "discharging" : (b.current_A > 0 ? "charging" : "idle"));
        Serial.printf("  Remain cap    : %.2f Ah\n",  b.remainCapacity_Ah);
        Serial.printf("  Nominal cap   : %.2f Ah\n",  b.nominalCapacity_Ah);
        Serial.printf("  Cycles        : %d\n",       b.cycleCount);
        Serial.printf("  SOC           : %d %%\n",    b.stateOfCharge_pct);
        Serial.printf("  Charge FET    : %s\n",       (b.fetStatus & 0x01) ? "ON" : "OFF");
        Serial.printf("  Discharge FET : %s\n",       (b.fetStatus & 0x02) ? "ON" : "OFF");
        Serial.printf("  Protection    : 0x%04X\n",   b.protectionStatus);
        for (uint8_t i = 0; i < b.numNTC && i < 8; i++)
            Serial.printf("  Temp[%d]       : %.1f °C\n", i, b.temperature_C[i]);
    }
    if (bmsData.cells.valid) {
        for (uint8_t i = 0; i < bmsData.cells.cellCount; i++)
            Serial.printf("  Cell[%02d]      : %d mV\n", i + 1, bmsData.cells.cellVoltage_mV[i]);
    }
    Serial.println("==============================\n");
}

// ─── Send command ────────────────────────────────────────────────────────────
void sendCommand(const uint8_t* cmd, size_t len) {
    if (!connected || !charTX) { Serial.println("[CMD] Not connected"); return; }
    charTX->writeValue(const_cast<uint8_t*>(cmd), len, true);
    Serial.printf("[CMD] Sent 0x%02X\n", cmd[2]);
}

// ─── Setup ───────────────────────────────────────────────────────────────────
void setup() {
    Serial.begin(115200);
    Serial.println("\n[INIT] JBD BMS BLE Monitor");
    Serial.printf("[INIT] Looking for BMS name containing: \"%s\"\n", BMS_DEVICE_NAME);

    BLEDevice::init("ESP32-BMS-Reader");

    BLEScan* scan = BLEDevice::getScan();
    scan->setAdvertisedDeviceCallbacks(new ScanCallbacks());
    scan->setActiveScan(true);
    scan->setInterval(100);
    scan->setWindow(99);
    Serial.println("[SCAN] Starting initial scan (10s)...");
    scan->start(10, false);
}

// ─── Loop ────────────────────────────────────────────────────────────────────
void loop() {
    static unsigned long lastPoll = 0;

    // ── Device not found yet → keep scanning ─────────────────────────────────
    if (!deviceFound) {
        Serial.println("[SCAN] Device not found – rescanning for 5s...");
        BLEDevice::getScan()->start(5, false);
        delay(5000);
        return;
    }

    // ── Not connected → attempt connection ───────────────────────────────────
    if (!connected) {
        Serial.println("[BLE] Not connected – attempting...");
        if (!connectToBMS()) {
            Serial.println("[BLE] Failed – retrying in 5s");
            delay(5000);
        }
        return;
    }

    // ── Lost connection ───────────────────────────────────────────────────────
    if (!bleClient->isConnected()) {
        Serial.println("[BLE] Connection lost!");
        connected = false;
        charTX    = nullptr;
        rxLen     = 0;
        return;
    }

    // ── Periodic poll ─────────────────────────────────────────────────────────
    unsigned long now = millis();
    if (now - lastPoll >= POLL_INTERVAL_MS) {
        lastPoll = now;
        Serial.println("[POLL] Requesting basic info + cell voltages...");
        sendCommand(CMD_BASIC_INFO, sizeof(CMD_BASIC_INFO));
        delay(300);  // small gap so responses don't collide in the RX buffer
        sendCommand(CMD_CELL_VOLT,  sizeof(CMD_CELL_VOLT));
    }

    delay(10);
}
