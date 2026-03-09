#include "jbd_bms.h"
#include <NimBLEDevice.h>

// ─── BLE UUIDs ────────────────────────────────────────────────────────────────
#define JBD_SERVICE_UUID "0000ff00-0000-1000-8000-00805f9b34fb"
#define JBD_CHAR_RX_UUID "0000ff01-0000-1000-8000-00805f9b34fb"
#define JBD_CHAR_TX_UUID "0000ff02-0000-1000-8000-00805f9b34fb"

// ─── Command frames ───────────────────────────────────────────────────────────
static const uint8_t CMD_BASIC_INFO[] = {0xDD, 0xA5, 0x03, 0x00, 0xFF, 0xFD, 0x77};
static const uint8_t CMD_CELL_VOLT[]  = {0xDD, 0xA5, 0x04, 0x00, 0xFF, 0xFC, 0x77};

// ─── Internal state ───────────────────────────────────────────────────────────
static BmsData                     s_data;
static BmsState                    s_state          = BmsState::SCANNING;
static NimBLEClient*               s_client         = nullptr;
static NimBLERemoteCharacteristic* s_charTX         = nullptr;
static NimBLEAddress               s_targetAddress;

static char     s_deviceName[64] = "JBD-SP";
static uint32_t s_pollMs         = 5000;
static uint32_t s_lastPollMs     = 0;
static uint32_t s_lastScanEndMs  = 0;
static bool     s_deviceFound    = false;
static bool     s_pendingConnect = false;
static bool     s_scanActive     = false;
static bool     s_basicSent      = false;
static uint32_t s_basicSentMs    = 0;
static bool     s_cellSent       = false;
static uint8_t  s_fetCmd         = 0x00;
static bool     s_fetPending     = false;
static uint8_t  s_rxBuf[256];
static uint16_t s_rxLen          = 0;

#define SCAN_COOLDOWN_MS 5000

// ─── Forward declarations ─────────────────────────────────────────────────────
static void parseBasicInfo(const uint8_t* buf, uint16_t len);
static void parseCellVoltages(const uint8_t* buf, uint16_t len);
static void printBmsData();
static bool doConnect();
static void resetBmsData();
static void startScan();

// ─── Notification callback ────────────────────────────────────────────────────
static void notifyCallback(NimBLERemoteCharacteristic*, uint8_t* pData,
                           size_t length, bool) {
    if (s_rxLen + length >= sizeof(s_rxBuf)) {
        Serial.println("[BMS RX] Buffer overflow – reset");
        s_rxLen = 0;
    }
    memcpy(s_rxBuf + s_rxLen, pData, length);
    s_rxLen += (uint16_t)length;

    // Wait for end-of-frame marker
    if (s_rxBuf[s_rxLen - 1] != 0x77) return;
    if (s_rxBuf[0] != 0xDD) { s_rxLen = 0; return; }

    uint8_t cmd = s_rxBuf[1];
    if      (cmd == 0x03) parseBasicInfo(s_rxBuf, s_rxLen);
    else if (cmd == 0x04) { parseCellVoltages(s_rxBuf, s_rxLen); printBmsData(); }
    else if (cmd == 0xE1) {
        Serial.printf("[BMS FET] Response: %s\n", s_rxBuf[2] == 0x00 ? "OK" : "ERR");
    }
    s_rxLen = 0;
}

// ─── Scan callbacks ───────────────────────────────────────────────────────────
class BmsScanCallbacks : public NimBLEScanCallbacks {
    void onResult(const NimBLEAdvertisedDevice* dev) override {
        // Log every device so we can see what's being found
        Serial.printf("[BMS SCAN] addr=%s  name=\"%s\"  RSSI=%d  services=%d\n",
                  dev->getAddress().toString().c_str(),
                  dev->getName().c_str(),
                  dev->getRSSI(),
                  dev->getServiceUUIDCount());

        bool nameMatch = strlen(s_deviceName) > 0 &&
                         dev->getName().find(s_deviceName) != std::string::npos;
        bool uuidMatch = dev->isAdvertisingService(
                             NimBLEUUID("0000ff00-0000-1000-8000-00805f9b34fb"));

        if (nameMatch || uuidMatch) {
        Serial.printf("[BMS SCAN] >>> TARGET FOUND: %s (%s)\n",
                    dev->getName().c_str(),
                    dev->getAddress().toString().c_str());

        // Force address type to random (1) since a5:... is a random address
        s_targetAddress  = NimBLEAddress(dev->getAddress().toString().c_str(), 1);
        s_deviceFound    = true;
        s_pendingConnect = true;
        NimBLEDevice::getScan()->stop();
    }
    }

    void onScanEnd(const NimBLEScanResults&, int reason) override {
        Serial.printf("[BMS SCAN] Scan ended  reason=%d\n", reason);
        s_scanActive    = false;
        s_lastScanEndMs = millis();
    }
};

static BmsScanCallbacks s_scanCallbacks;

// ─── Start scan ───────────────────────────────────────────────────────────────
static void startScan() {
    if (s_scanActive) return;
    if (millis() - s_lastScanEndMs < SCAN_COOLDOWN_MS) return;

    s_scanActive = true;
    bool started = NimBLEDevice::getScan()->start(0, false);  // ← 0 = scan indefinitely
    Serial.printf("[BMS SCAN] indefinite scan started, result=%d\n", started);
    if (!started) {
        s_scanActive = false;
        s_lastScanEndMs = millis();
    }
}




// ─── Connect ──────────────────────────────────────────────────────────────────
static bool doConnect() {
    Serial.printf("[BMS BLE] Connecting to %s  type=%d\n",
              s_targetAddress.toString().c_str(),
              (int)s_targetAddress.getType());
    s_client = NimBLEDevice::createClient();
    s_client->setConnectTimeout(10);  // ← add this, default may be too short

    if (!s_client->connect(s_targetAddress, true)) {
        Serial.printf("[BMS BLE] Connect failed  rc=%d\n",
                      s_client->getLastError());   // ← add error code
        NimBLEDevice::deleteClient(s_client);
        s_client = nullptr;
        return false;
    }

    NimBLERemoteService* svc = s_client->getService(JBD_SERVICE_UUID);
    if (!svc) {
        Serial.println("[BMS BLE] Service not found");
        s_client->disconnect();
        return false;
    }

    NimBLERemoteCharacteristic* charRX = svc->getCharacteristic(JBD_CHAR_RX_UUID);
    if (!charRX) {
        Serial.println("[BMS BLE] RX char missing");
        s_client->disconnect();
        return false;
    }

    if (charRX->canNotify()) {
        charRX->subscribe(true, notifyCallback);
    }

    s_charTX = svc->getCharacteristic(JBD_CHAR_TX_UUID);
    if (!s_charTX) {
        Serial.println("[BMS BLE] TX char missing");
        s_client->disconnect();
        return false;
    }

    if (s_fetCmd != 0x00) s_fetPending = true;
    Serial.println("[BMS BLE] Connected and ready");
    return true;
}

// ─── Send helpers ─────────────────────────────────────────────────────────────
static void sendCommand(const uint8_t* cmd, size_t len) {
    if (!s_charTX) return;
    s_charTX->writeValue(const_cast<uint8_t*>(cmd), len, true);
}

static uint16_t calcChecksum(const uint8_t* data, uint8_t len) {
    uint16_t sum = 0;
    for (uint8_t i = 0; i < len; i++) sum += data[i];
    return 0x10000 - sum;
}

static void sendMosCommand(uint8_t xx) {
    uint8_t tmp[]   = {0xE1, 0x02, 0x00, xx};
    uint16_t chk    = calcChecksum(tmp, sizeof(tmp));
    uint8_t frame[] = {
        0xDD, 0x5A, 0xE1, 0x02, 0x00, xx,
        (uint8_t)(chk >> 8), (uint8_t)(chk & 0xFF), 0x77
    };
    s_charTX->writeValue(frame, sizeof(frame), true);
}

// ─── Reset ────────────────────────────────────────────────────────────────────
static void resetBmsData() {
    memset(&s_data, 0, sizeof(s_data));
    s_data.basic.valid  = false;
    s_data.cells.valid  = false;
    s_data.lastUpdateMs = 0;
    Serial.println("[BMS] Data reset to defaults");
}

// ─── Parsers ──────────────────────────────────────────────────────────────────
static void parseBasicInfo(const uint8_t* buf, uint16_t) {
    if (buf[2] != 0x00 || buf[3] < 23) return;
    const uint8_t* d     = buf + 4;
    BmsBasicInfo&  b     = s_data.basic;
    b.totalVoltage_V     = ((d[0]  << 8) | d[1])  * 0.01f;
    b.current_A          = (int16_t)((d[2] << 8) | d[3]) * 0.01f;
    b.remainCapacity_Ah  = ((d[4]  << 8) | d[5])  * 0.01f;
    b.nominalCapacity_Ah = ((d[6]  << 8) | d[7])  * 0.01f;
    b.cycleCount         = (d[8]   << 8) | d[9];
    b.protectionStatus   = (d[16]  << 8) | d[17];
    b.stateOfCharge_pct  = d[19];
    b.fetStatus          = d[20];
    b.numCells           = d[21];
    b.numNTC             = d[22];
    for (uint8_t i = 0; i < b.numNTC && i < 8; i++) {
        uint16_t raw       = (d[23 + i*2] << 8) | d[24 + i*2];
        b.temperature_C[i] = (raw - 2731) * 0.1f;
    }
    b.valid = true;
    Serial.printf("[BMS] Basic OK  %.2fV  %.2fA  SOC=%d%%\n",
                  b.totalVoltage_V, b.current_A, b.stateOfCharge_pct);
}

static void parseCellVoltages(const uint8_t* buf, uint16_t) {
    if (buf[2] != 0x00) return;
    const uint8_t* d = buf + 4;
    BmsCellData&   c = s_data.cells;
    c.cellCount      = buf[3] / 2;
    for (uint8_t i = 0; i < c.cellCount && i < 32; i++)
        c.cellVoltage_mV[i] = (d[i*2] << 8) | d[i*2+1];
    c.valid             = true;
    s_data.lastUpdateMs = millis();
}

static void printBmsData() {
    if (!s_data.basic.valid) return;
    BmsBasicInfo& b = s_data.basic;
    Serial.printf("[BMS] %.2fV  %.2fA  SOC=%d%%  "
                  "C-FET=%s  D-FET=%s  Cycles=%d\n",
        b.totalVoltage_V, b.current_A, b.stateOfCharge_pct,
        (b.fetStatus & 0x01) ? "ON" : "OFF",
        (b.fetStatus & 0x02) ? "ON" : "OFF",
        b.cycleCount);
    if (s_data.cells.valid) {
        for (uint8_t i = 0; i < s_data.cells.cellCount; i++)
            Serial.printf("  C%02d: %d mV\n", i+1, s_data.cells.cellVoltage_mV[i]);
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
// Public: init / task
// ═══════════════════════════════════════════════════════════════════════════════

void bmsInit(const char* deviceName, uint32_t pollMs) {
    strncpy(s_deviceName, deviceName, sizeof(s_deviceName) - 1);
    s_pollMs = pollMs;
    resetBmsData();

    NimBLEDevice::init("ESP32-BMS");
    NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_RANDOM);  // ← add this
    NimBLEDevice::setSecurityAuth(false, false, false);
    NimBLEDevice::setPower(3);
    delay(500);

    // Configure scan ONCE here — not inside startScan()
    NimBLEScan* scan = NimBLEDevice::getScan();
    scan->setScanCallbacks(&s_scanCallbacks, true);
    scan->setActiveScan(false);   // passive — JBD BMS works better with this
    scan->setInterval(100);
    scan->setWindow(100);
    // ← do NOT call setMaxResults(0)

    Serial.printf("[BMS] Init – scanning for \"%s\"  poll=%lums\n",
                  s_deviceName, s_pollMs);
    s_state = BmsState::SCANNING;
    startScan();
}


void bmsTask() {
    uint32_t now = millis();
    switch (s_state) {

    case BmsState::SCANNING:

        // Stop indefinite scan after 30s and restart after cooldown
        if (s_scanActive && millis() - s_lastScanEndMs > 30000) {
            NimBLEDevice::getScan()->stop();  // triggers onScanEnd → s_scanActive = false
        }
        if (s_deviceFound && s_pendingConnect) {
            s_pendingConnect = false;
            s_state          = BmsState::CONNECTING;
            Serial.println("[BMS] Device found – connecting");
        } else if (!s_scanActive) {
            startScan();
        }
        break;

    case BmsState::CONNECTING:
        if (doConnect()) {
            s_state      = BmsState::CONNECTED;
            s_lastPollMs = now;
            s_basicSent  = false;
            s_cellSent   = false;
        } else {
            Serial.println("[BMS] Connect failed – back to scanning");
            resetBmsData();
            s_deviceFound   = false;
            s_state         = BmsState::SCANNING;
            s_lastScanEndMs = now;   // enforce cooldown before next scan
        }
        break;

    case BmsState::CONNECTED:
        if (!s_client || !s_client->isConnected()) {
            Serial.println("[BMS] Connection lost");
            s_state  = BmsState::DISCONNECTED;
            s_charTX = nullptr;
            s_rxLen  = 0;
            break;
        }

        if (s_fetPending) {
            sendMosCommand(s_fetCmd);
            s_fetPending = false;
        }

        if (!s_basicSent && now - s_lastPollMs >= s_pollMs) {
            sendCommand(CMD_BASIC_INFO, sizeof(CMD_BASIC_INFO));
            s_basicSent   = true;
            s_basicSentMs = now;
            s_cellSent    = false;
        }
        if (s_basicSent && !s_cellSent && now - s_basicSentMs >= 300) {
            sendCommand(CMD_CELL_VOLT, sizeof(CMD_CELL_VOLT));
            s_cellSent   = true;
            s_lastPollMs = now;
            s_basicSent  = false;
        }
        break;

    case BmsState::DISCONNECTED:
        if (s_client) {
            NimBLEDevice::deleteClient(s_client);
            s_client = nullptr;
        }
        s_charTX      = nullptr;
        s_rxLen       = 0;
        s_deviceFound = false;
        s_fetPending  = (s_fetCmd != 0x00);
        resetBmsData();
        s_state         = BmsState::SCANNING;
        s_lastScanEndMs = now;   // enforce cooldown before first scan after disconnect
        Serial.println("[BMS] Disconnected – will rescan");
        break;
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
// Public: API
// ═══════════════════════════════════════════════════════════════════════════════

const BmsData& bmsGetData()           { return s_data; }
bool     bmsIsDataValid()             { return s_data.basic.valid && s_data.cells.valid; }
BmsState bmsGetState()                { return s_state; }
float    bmsGetVoltage()              { return s_data.basic.valid ? s_data.basic.totalVoltage_V    : 0.0f; }
float    bmsGetCurrent()              { return s_data.basic.valid ? s_data.basic.current_A         : 0.0f; }
uint8_t  bmsGetSOC()                  { return s_data.basic.valid ? s_data.basic.stateOfCharge_pct : 0; }
bool     bmsIsCharging()              { return s_data.basic.valid && s_data.basic.current_A > 0.0f; }
bool     bmsIsDischarging()           { return s_data.basic.valid && s_data.basic.current_A < 0.0f; }
bool     bmsChargeFetOn()             { return s_data.basic.valid && (s_data.basic.fetStatus & 0x01); }
bool     bmsdischargeFetOn()          { return s_data.basic.valid && (s_data.basic.fetStatus & 0x02); }

float bmsGetTemperature(uint8_t i) {
    return (s_data.basic.valid && i < s_data.basic.numNTC)
           ? s_data.basic.temperature_C[i] : 0.0f;
}
uint16_t bmsGetCellVoltage(uint8_t i) {
    return (s_data.cells.valid && i < s_data.cells.cellCount)
           ? s_data.cells.cellVoltage_mV[i] : 0;
}

void bmsSetFets(bool chargeEn, bool dischargeEn) {
    uint8_t xx = 0x00;
    if (!chargeEn)    xx |= 0x01;
    if (!dischargeEn) xx |= 0x02;
    s_fetCmd     = xx;
    s_fetPending = true;
    Serial.printf("[BMS FET] Queued: charge=%s  discharge=%s\n",
                  chargeEn ? "ON" : "OFF", dischargeEn ? "ON" : "OFF");
}
void bmsSetChargeFet(bool en)    { bmsSetFets(en,  !(s_fetCmd & 0x02)); }
void bmsSetDischargeFet(bool en) { bmsSetFets(!(s_fetCmd & 0x01), en); }
void bmsApplyFetState()          { s_fetPending = true; }
