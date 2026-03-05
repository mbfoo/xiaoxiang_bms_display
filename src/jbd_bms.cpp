#include "jbd_bms.h"
#include <BLEDevice.h>
#include <BLEClient.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>

// ─── BLE UUIDs ────────────────────────────────────────────────────────────────
#define JBD_SERVICE_UUID "0000ff00-0000-1000-8000-00805f9b34fb"
#define JBD_CHAR_RX_UUID "0000ff01-0000-1000-8000-00805f9b34fb"
#define JBD_CHAR_TX_UUID "0000ff02-0000-1000-8000-00805f9b34fb"

// ─── Command frames ───────────────────────────────────────────────────────────
static const uint8_t CMD_BASIC_INFO[] = {0xDD, 0xA5, 0x03, 0x00, 0xFF, 0xFD, 0x77};
static const uint8_t CMD_CELL_VOLT[]  = {0xDD, 0xA5, 0x04, 0x00, 0xFF, 0xFC, 0x77};

// ─── Internal state ───────────────────────────────────────────────────────────
static BmsData               s_data;
static BmsState              s_state        = BmsState::SCANNING;
static BLEClient*            s_client       = nullptr;
static BLERemoteCharacteristic* s_charTX    = nullptr;
static BLEAdvertisedDevice*  s_targetDevice = nullptr;

static char     s_deviceName[64]   = "***REMOVED***";
static uint32_t s_pollMs           = 5000;

// Scan / reconnect timing
static uint32_t s_lastScanMs       = 0;
static uint32_t s_lastPollMs       = 0;
static uint32_t s_connectAttemptMs = 0;
static bool     s_deviceFound      = false;
static bool     s_pendingConnect   = false;

// Poll sequencing: first send basic, then after a short gap send cells
static bool     s_basicSent        = false;
static uint32_t s_basicSentMs      = 0;
static bool     s_cellSent         = false;

// RX reassembly buffer
static uint8_t  s_rxBuf[256];
static uint16_t s_rxLen            = 0;

// ─── Desired FET state (persisted across reconnects) ─────────────────────────
// Bit 0 = charge disabled, bit 1 = discharge disabled  (0x00 = both on)
static uint8_t  s_fetCmd          = 0x00;   // last requested state
static bool     s_fetPending      = false;  // needs to be sent to BMS

static bool s_scanActive = false;   // true while a BLE scan is in progress


// ─── Internal helpers (forward declarations) ──────────────────────────────────
static void parseBasicInfo(const uint8_t* buf, uint16_t len);
static void parseCellVoltages(const uint8_t* buf, uint16_t len);
static void printBmsData();
static bool doConnect();
static void sendCommand(const uint8_t* cmd, size_t len);

// ─── BLE notification callback ────────────────────────────────────────────────
static void notifyCallback(BLERemoteCharacteristic*, uint8_t* pData, size_t length, bool) {
    Serial.printf("[BMS RX] %d bytes\n", length);

    if (s_rxLen + length >= sizeof(s_rxBuf)) {
        Serial.println("[BMS RX] Buffer overflow – reset");
        s_rxLen = 0;
    }
    memcpy(s_rxBuf + s_rxLen, pData, length);
    s_rxLen += length;

    if (s_rxBuf[s_rxLen - 1] != 0x77) {
        Serial.println("[BMS RX] Incomplete frame, waiting...");
        return;
    }
    if (s_rxBuf[0] != 0xDD) {
        Serial.println("[BMS RX] Bad header – discard");
        s_rxLen = 0;
        return;
    }

    uint8_t cmd = s_rxBuf[1];
    Serial.printf("[BMS RX] Frame complete cmd=0x%02X len=%d\n", cmd, s_rxLen);

    if      (cmd == 0x03) parseBasicInfo(s_rxBuf, s_rxLen);
    else if (cmd == 0x04) { parseCellVoltages(s_rxBuf, s_rxLen); printBmsData(); }
    else if (cmd == 0xE1) {
        if (s_rxBuf[2] == 0x00)
            Serial.println("[BMS FET] MOS command acknowledged OK");
        else
            Serial.printf("[BMS FET] MOS command error  status=0x%02X\n", s_rxBuf[2]);
    }
    else Serial.printf("[BMS RX] Unknown cmd 0x%02X\n", cmd);

    s_rxLen = 0;
}

static void onScanComplete(BLEScanResults results) {
    Serial.printf("[BMS SCAN] Scan window done  (%d devices seen)\n",
                  results.getCount());
    s_scanActive = false;   // bmsTask() will restart if still needed
}

static void startScan() {
    if (s_scanActive) return;   // already running
    Serial.println("[BMS SCAN] Starting 5-second scan window...");
    BLEDevice::getScan()->clearResults();
    // Third parameter is_continue=false: fresh results each window
    BLEDevice::getScan()->start(5, onScanComplete, false);
    s_scanActive = true;
}


// ─── BLE scan callback ────────────────────────────────────────────────────────
class BmsScanCallbacks : public BLEAdvertisedDeviceCallbacks {
    void onResult(BLEAdvertisedDevice dev) override {
        Serial.printf("[BMS SCAN] Found: %s\n", dev.getName().c_str());
        if (dev.getName().indexOf(s_deviceName) != -1) {
            Serial.printf("[BMS SCAN] Target matched: %s\n", dev.getName().c_str());
            if (s_targetDevice) delete s_targetDevice;
            s_targetDevice   = new BLEAdvertisedDevice(dev);
            s_deviceFound    = true;
            s_pendingConnect = true;
            // Stop the scan early so we connect faster
            BLEDevice::getScan()->stop();
            s_scanActive = false;
        }
    }
};

static BmsScanCallbacks s_scanCallbacks;

// ─── Connect ──────────────────────────────────────────────────────────────────
static bool doConnect() {
    Serial.println("[BMS BLE] Connecting...");
    s_client = BLEDevice::createClient();

    if (!s_client->connect(s_targetDevice)) {
        Serial.println("[BMS BLE] Connection failed");
        delete s_client;
        s_client = nullptr;
        return false;
    }
    Serial.printf("[BMS BLE] Connected to %s\n", s_targetDevice->getName().c_str());

    BLERemoteService* svc = s_client->getService(JBD_SERVICE_UUID);
    if (!svc) {
        Serial.println("[BMS BLE] Service not found");
        s_client->disconnect();
        return false;
    }

    BLERemoteCharacteristic* charRX = svc->getCharacteristic(JBD_CHAR_RX_UUID);
    if (!charRX) { Serial.println("[BMS BLE] RX char missing"); s_client->disconnect(); return false; }
    if (charRX->canNotify()) {
        charRX->registerForNotify(notifyCallback);
        Serial.println("[BMS BLE] Subscribed to notifications");
    }

    s_charTX = svc->getCharacteristic(JBD_CHAR_TX_UUID);
    if (!s_charTX) { Serial.println("[BMS BLE] TX char missing"); s_client->disconnect(); return false; }

    Serial.println("[BMS BLE] Ready");

    // Re-apply desired FET state after (re)connect
    if (s_fetCmd != 0x00) {
        Serial.printf("[BMS BLE] Replaying FET state 0x%02X after connect\n", s_fetCmd);
        s_fetPending = true;
    }

    return true;
}

// Checksum: 0x10000 - sum of all bytes from <cmd> through end of <data>
static uint16_t calcChecksum(const uint8_t* data, uint8_t len) {
    uint16_t sum = 0;
    for (uint8_t i = 0; i < len; i++) sum += data[i];
    return 0x10000 - sum;
}

// Builds and sends the MOS control frame:
//   DD 5A E1 02 00 <xx> <chk_h> <chk_l> 77
// xx: bit0=charge disabled, bit1=discharge disabled
// 0x00=both on  0x01=charge off  0x02=discharge off  0x03=both off
static void sendMosCommand(uint8_t xx) {
    // Bytes that enter the checksum: cmd(E1), len(02), data(00 xx)
    uint8_t checksumBytes[] = {0xE1, 0x02, 0x00, xx};
    uint16_t chk = calcChecksum(checksumBytes, sizeof(checksumBytes));

    uint8_t frame[] = {
        0xDD, 0x5A, 0xE1, 0x02,
        0x00, xx,
        (uint8_t)(chk >> 8), (uint8_t)(chk & 0xFF),
        0x77
    };

    Serial.printf("[BMS FET] Sending MOS cmd  xx=0x%02X  chk=0x%04X\n", xx, chk);
    s_charTX->writeValue(frame, sizeof(frame), true);
}

// ─── Send command ─────────────────────────────────────────────────────────────
static void sendCommand(const uint8_t* cmd, size_t len) {
    if (s_state != BmsState::CONNECTED || !s_charTX) {
        Serial.println("[BMS CMD] Not connected, skip");
        return;
    }
    s_charTX->writeValue(const_cast<uint8_t*>(cmd), len, true);
    Serial.printf("[BMS CMD] Sent 0x%02X\n", cmd[2]);
}

// ─── Parsers ──────────────────────────────────────────────────────────────────
static void parseBasicInfo(const uint8_t* buf, uint16_t) {
    if (buf[2] != 0x00) { Serial.printf("[BMS PARSE] Error status 0x%02X\n", buf[2]); return; }
    uint8_t dataLen     = buf[3];
    if (dataLen < 23)   { Serial.println("[BMS PARSE] Basic info too short"); return; }
    const uint8_t* d    = buf + 4;

    BmsBasicInfo& b         = s_data.basic;
    b.totalVoltage_V        = ((d[0] << 8) | d[1]) * 0.01f;
    b.current_A             = (int16_t)((d[2] << 8) | d[3]) * 0.01f;
    b.remainCapacity_Ah     = ((d[4] << 8) | d[5]) * 0.01f;
    b.nominalCapacity_Ah    = ((d[6] << 8) | d[7]) * 0.01f;
    b.cycleCount            = (d[8]  << 8) | d[9];
    b.protectionStatus      = (d[16] << 8) | d[17];
    b.stateOfCharge_pct     = d[19];
    b.fetStatus             = d[20];
    b.numCells              = d[21];
    b.numNTC                = d[22];

    for (uint8_t i = 0; i < b.numNTC && i < 8; i++) {
        uint16_t raw        = (d[23 + i * 2] << 8) | d[24 + i * 2];
        b.temperature_C[i]  = (raw - 2731) * 0.1f;
    }
    b.valid = true;
    Serial.printf("[BMS PARSE] Basic OK  %.2fV  %.2fA  SOC=%d%%\n",
                  b.totalVoltage_V, b.current_A, b.stateOfCharge_pct);
}

static void parseCellVoltages(const uint8_t* buf, uint16_t) {
    if (buf[2] != 0x00) { Serial.printf("[BMS PARSE] Cell error 0x%02X\n", buf[2]); return; }
    uint8_t dataLen      = buf[3];
    const uint8_t* d     = buf + 4;
    BmsCellData& c       = s_data.cells;
    c.cellCount          = dataLen / 2;
    for (uint8_t i = 0; i < c.cellCount && i < 32; i++)
        c.cellVoltage_mV[i] = (d[i * 2] << 8) | d[i * 2 + 1];
    c.valid              = true;
    s_data.lastUpdateMs  = millis();
    Serial.printf("[BMS PARSE] Cells OK  %d cells\n", c.cellCount);
}

static void printBmsData() {
    Serial.println("\n========== BMS DATA ==========");
    if (s_data.basic.valid) {
        BmsBasicInfo& b = s_data.basic;
        Serial.printf("  Pack voltage  : %.2f V\n",  b.totalVoltage_V);
        Serial.printf("  Current       : %.2f A  (%s)\n", b.current_A,
                      b.current_A < 0 ? "discharging" : (b.current_A > 0 ? "charging" : "idle"));
        Serial.printf("  Remain cap    : %.2f Ah\n", b.remainCapacity_Ah);
        Serial.printf("  Nominal cap   : %.2f Ah\n", b.nominalCapacity_Ah);
        Serial.printf("  Cycles        : %d\n",      b.cycleCount);
        Serial.printf("  SOC           : %d %%\n",   b.stateOfCharge_pct);
        Serial.printf("  Charge FET    : %s\n",      (b.fetStatus & 0x01) ? "ON" : "OFF");
        Serial.printf("  Discharge FET : %s\n",      (b.fetStatus & 0x02) ? "ON" : "OFF");
        Serial.printf("  Protection    : 0x%04X\n",  b.protectionStatus);
        for (uint8_t i = 0; i < b.numNTC && i < 8; i++)
            Serial.printf("  Temp[%d]       : %.1f C\n", i, b.temperature_C[i]);
    }
    if (s_data.cells.valid) {
        for (uint8_t i = 0; i < s_data.cells.cellCount; i++)
            Serial.printf("  Cell[%02d]      : %d mV\n", i + 1, s_data.cells.cellVoltage_mV[i]);
    }
    Serial.println("==============================\n");
}

// ═══════════════════════════════════════════════════════════════════════════════
// Public: init / task
// ═══════════════════════════════════════════════════════════════════════════════

void bmsInit(const char* deviceName, uint32_t pollMs) {
    strncpy(s_deviceName, deviceName, sizeof(s_deviceName) - 1);
    s_pollMs = pollMs;

    memset(&s_data, 0, sizeof(s_data));

    BLEDevice::init("ESP32-BMS");

    BLEScan* scan = BLEDevice::getScan();
    scan->setAdvertisedDeviceCallbacks(&s_scanCallbacks);
    scan->setActiveScan(true);
    scan->setInterval(100);
    scan->setWindow(99);

    Serial.printf("[BMS] Init – looking for \"%s\"  poll=%lums\n",
                  s_deviceName, s_pollMs);

    s_state = BmsState::SCANNING;
    startScan();   // <-- non-blocking
}


void bmsTask() {
    uint32_t now = millis();

    switch (s_state) {

    // ── SCANNING ──────────────────────────────────────────────────────────────
    case BmsState::SCANNING:
        if (s_deviceFound && s_pendingConnect) {
            // Device was flagged by onResult callback; scan already stopped there
            s_scanActive     = false;
            s_pendingConnect = false;
            s_state          = BmsState::CONNECTING;
            Serial.println("[BMS] Device found – initiating connect");
        } else if (!s_scanActive) {
            // Previous 5-second window ended without finding the device – restart
            startScan();
        }
        // loop() is never blocked here; startScan() returns immediately
        break;

    // ── CONNECTING ────────────────────────────────────────────────────────────
    case BmsState::CONNECTING:
        // doConnect() is blocking internally (BLE stack), but only called once
        // and only enters here after scan found the device
        if (doConnect()) {
            s_state      = BmsState::CONNECTED;
            s_lastPollMs = now;
            s_basicSent  = false;
            s_cellSent   = false;
        } else {
            Serial.println("[BMS] Connect failed – back to scanning");
            s_deviceFound = false;
            s_state       = BmsState::SCANNING;
            s_lastScanMs  = 0;  // force immediate rescan
        }
        break;

    // ── CONNECTED ─────────────────────────────────────────────────────────────
    case BmsState::CONNECTED:
        // Send queued FET command if pending
        if (s_fetPending) {
            sendMosCommand(s_fetCmd);
            s_fetPending = false;
        }

        if (!s_client || !s_client->isConnected()) {
            Serial.println("[BMS] Connection lost");
            s_state       = BmsState::DISCONNECTED;
            s_charTX      = nullptr;
            s_rxLen       = 0;
            break;
        }

        // Step 1: send basic info request
        if (!s_basicSent && (now - s_lastPollMs >= s_pollMs)) {
            sendCommand(CMD_BASIC_INFO, sizeof(CMD_BASIC_INFO));
            s_basicSent   = true;
            s_basicSentMs = now;
            s_cellSent    = false;
        }

        // Step 2: send cell voltage request 300 ms after basic info
        if (s_basicSent && !s_cellSent && (now - s_basicSentMs >= 300)) {
            sendCommand(CMD_CELL_VOLT, sizeof(CMD_CELL_VOLT));
            s_cellSent    = true;
            s_lastPollMs  = now;   // reset poll timer after full cycle
            s_basicSent   = false;
        }
        break;

    // ── DISCONNECTED ─────────────────────────────────────────────────────────
    case BmsState::DISCONNECTED:
        if (s_client) { delete s_client; s_client = nullptr; }
        s_charTX      = nullptr;
        s_rxLen       = 0;
        s_deviceFound = false;
        s_fetPending  = (s_fetCmd != 0x00);
        s_state       = BmsState::SCANNING;
        Serial.println("[BMS] Reconnecting – scanning...");
        startScan();   // <-- non-blocking
        break;
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
// Public: API
// ═══════════════════════════════════════════════════════════════════════════════

const BmsData& bmsGetData()                  { return s_data; }
bool           bmsIsDataValid()              { return s_data.basic.valid && s_data.cells.valid; }
BmsState       bmsGetState()                 { return s_state; }

float    bmsGetVoltage()                     { return s_data.basic.valid ? s_data.basic.totalVoltage_V    : 0.0f; }
float    bmsGetCurrent()                     { return s_data.basic.valid ? s_data.basic.current_A         : 0.0f; }
uint8_t  bmsGetSOC()                         { return s_data.basic.valid ? s_data.basic.stateOfCharge_pct : 0; }
bool     bmsIsCharging()                     { return s_data.basic.valid && s_data.basic.current_A > 0.0f; }
bool     bmsIsDischarging()                  { return s_data.basic.valid && s_data.basic.current_A < 0.0f; }
bool     bmsChargeFetOn()                    { return s_data.basic.valid && (s_data.basic.fetStatus & 0x01); }
bool     bmsdischargeFetOn()                 { return s_data.basic.valid && (s_data.basic.fetStatus & 0x02); }

float bmsGetTemperature(uint8_t idx) {
    if (!s_data.basic.valid || idx >= s_data.basic.numNTC) return 0.0f;
    return s_data.basic.temperature_C[idx];
}

uint16_t bmsGetCellVoltage(uint8_t idx) {
    if (!s_data.cells.valid || idx >= s_data.cells.cellCount) return 0;
    return s_data.cells.cellVoltage_mV[idx];
}

// ─── FET control API ──────────────────────────────────────────────────────────

void bmsSetFets(bool chargeEnable, bool dischargeEnable) {
    uint8_t xx = 0x00;
    if (!chargeEnable)    xx |= 0x01;   // bit0 = charge disabled
    if (!dischargeEnable) xx |= 0x02;   // bit1 = discharge disabled

    Serial.printf("[BMS FET] Requested: charge=%s  discharge=%s  (xx=0x%02X)\n",
                  chargeEnable ? "ON" : "OFF",
                  dischargeEnable ? "ON" : "OFF", xx);

    s_fetCmd     = xx;
    s_fetPending = true;   // bmsTask() will send it on next CONNECTED iteration
}

void bmsSetChargeFet(bool enable) {
    // Preserve current discharge state, only change charge bit
    bool dischargeOn = !(s_fetCmd & 0x02);
    bmsSetFets(enable, dischargeOn);
}

void bmsSetDischargeFet(bool enable) {
    // Preserve current charge state, only change discharge bit
    bool chargeOn = !(s_fetCmd & 0x01);
    bmsSetFets(chargeOn, enable);
}

void bmsApplyFetState() {
    s_fetPending = true;
}