#include "config_store.h"
#include "config.h"
#include <EEPROM.h>

// ─── EEPROM layout ────────────────────────────────────────────────────────────
//
//  [0..3]   magic       (0xBEEFC0DE)
//  [4]      version     (CONFIG_VERSION)
//  [5..8]   dataSize    (sizeof ConfigData, sanity check on load)
//  [9..]    ConfigData
//  [9+sizeof(ConfigData)..+3]  CRC32 of the ConfigData bytes only
//
// Total size is always calculated from the struct, never hard-coded.

#define EEPROM_MAGIC     0xBEEFC0DE
#define EEPROM_ADDR      0           // start address

// ─── Default values ───────────────────────────────────────────────────────────
static const ConfigData k_defaults = {
    /* wifiSsid       */ CONFIG_WIFI_SSID
    /* wifiPassword   */ CONFIG_WIFI_PASSWORD,
    /* bmsDeviceName  */ CONFIG_BMS_BLE_NAME,
    /* mqttServer     */ CONFIG_MQTT_SERVER,
    /* mqttTopic      */ CONFIG_MQTT_TOPIC,
    /* maxChargeSoc    */ CONFIG_MAX_CHARGE_SOC,
    /* socLimitEnabled */ CONFIG_SOC_LIMIT_ENABLED
};

// ─── On-disk header ───────────────────────────────────────────────────────────
struct __attribute__((packed)) EepromHeader {
    uint32_t magic;
    uint8_t  version;
    uint16_t dataSize;   // sizeof(ConfigData) at write time
};

// Total EEPROM block size
static constexpr size_t BLOCK_SIZE =
    sizeof(EepromHeader) + sizeof(ConfigData) + sizeof(uint32_t);

// ─── Runtime state ────────────────────────────────────────────────────────────
static ConfigData s_config;
static bool       s_valid = false;

// ─── CRC32 (no external library needed) ──────────────────────────────────────
static uint32_t crc32(const uint8_t* data, size_t len) {
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320 & -(crc & 1));
    }
    return ~crc;
}

// ─── Low-level EEPROM helpers ─────────────────────────────────────────────────
static void eepromWriteBlock(const ConfigData& cfg) {
    EepromHeader hdr;
    hdr.magic    = EEPROM_MAGIC;
    hdr.version  = CONFIG_VERSION;
    hdr.dataSize = sizeof(ConfigData);

    uint32_t chk = crc32(reinterpret_cast<const uint8_t*>(&cfg), sizeof(ConfigData));

    int addr = EEPROM_ADDR;
    EEPROM.put(addr, hdr);           addr += sizeof(hdr);
    EEPROM.put(addr, cfg);           addr += sizeof(cfg);
    EEPROM.put(addr, chk);

    EEPROM.commit();
    Serial.printf("[CFG] Saved to EEPROM  version=%d  crc=0x%08X\n",
                  CONFIG_VERSION, chk);
}

static bool eepromReadBlock(ConfigData& cfg) {
    EepromHeader hdr;
    int addr = EEPROM_ADDR;
    EEPROM.get(addr, hdr);           addr += sizeof(hdr);
    EEPROM.get(addr, cfg);           addr += sizeof(cfg);

    uint32_t storedCrc, calcCrc;
    EEPROM.get(addr, storedCrc);
    calcCrc = crc32(reinterpret_cast<const uint8_t*>(&cfg), sizeof(ConfigData));

    if (hdr.magic != EEPROM_MAGIC) {
        Serial.println("[CFG] EEPROM magic mismatch – using defaults");
        return false;
    }
    if (hdr.version != CONFIG_VERSION) {
        Serial.printf("[CFG] Version mismatch (stored=%d current=%d) – using defaults\n",
                      hdr.version, CONFIG_VERSION);
        // Future: migrate fields here instead of discarding
        return false;
    }
    if (hdr.dataSize != sizeof(ConfigData)) {
        Serial.printf("[CFG] Struct size mismatch (stored=%d current=%d) – using defaults\n",
                      hdr.dataSize, sizeof(ConfigData));
        return false;
    }
    if (storedCrc != calcCrc) {
        Serial.printf("[CFG] CRC fail (stored=0x%08X calc=0x%08X) – using defaults\n",
                      storedCrc, calcCrc);
        return false;
    }

    Serial.printf("[CFG] Loaded from EEPROM  version=%d  crc=0x%08X  OK\n",
                  hdr.version, calcCrc);
    return true;
}

// ─── Null-termination-safe string copy ───────────────────────────────────────
static void safeCopy(char* dst, const char* src, size_t maxLen) {
    strncpy(dst, src, maxLen - 1);
    dst[maxLen - 1] = '\0';
}

// ═══════════════════════════════════════════════════════════════════════════════
// Public: init / persist
// ═══════════════════════════════════════════════════════════════════════════════

void configInit() {
    EEPROM.begin(BLOCK_SIZE + 16);   // small headroom for alignment

    Serial.printf("[CFG] Init  block=%d bytes  EEPROM=%d bytes\n",
                  BLOCK_SIZE, BLOCK_SIZE + 16);

    if (eepromReadBlock(s_config)) {
        s_valid = true;
    } else {
        s_config = k_defaults;
        s_valid  = false;
        eepromWriteBlock(s_config);   // write defaults so EEPROM is never blank
    }
}

void configSave() {
    eepromWriteBlock(s_config);
    s_valid = true;
}

void configResetDefaults() {
    Serial.println("[CFG] Resetting to defaults");
    s_config = k_defaults;
    s_valid  = false;
    eepromWriteBlock(s_config);
}

bool configIsValid() { return s_valid; }

// ═══════════════════════════════════════════════════════════════════════════════
// Public: bulk access
// ═══════════════════════════════════════════════════════════════════════════════

const ConfigData& configGet() { return s_config; }

void configSet(const ConfigData& data) {
    s_config = data;
    configSave();
}

// ═══════════════════════════════════════════════════════════════════════════════
// Public: getters
// ═══════════════════════════════════════════════════════════════════════════════

const char* configGetWifiSsid()       { return s_config.wifiSsid; }
const char* configGetWifiPassword()   { return s_config.wifiPassword; }
const char* configGetBmsDeviceName()  { return s_config.bmsDeviceName; }
const char* configGetMqttServer()     { return s_config.mqttServer; }
const char* configGetMqttTopic()      { return s_config.mqttTopic; }
uint8_t configGetMaxChargeSoc()          { return s_config.maxChargeSoc; }
bool    configGetSocLimitEnabled()       { return s_config.socLimitEnabled; }

// ═══════════════════════════════════════════════════════════════════════════════
// Public: setters  (caller must call configSave() to persist)
// ═══════════════════════════════════════════════════════════════════════════════

void configSetWifiSsid      (const char* v) { safeCopy(s_config.wifiSsid,       v, CFG_SSID_LEN);        }
void configSetWifiPassword  (const char* v) { safeCopy(s_config.wifiPassword,   v, CFG_PASSWORD_LEN);    }
void configSetBmsDeviceName (const char* v) { safeCopy(s_config.bmsDeviceName,  v, CFG_BMS_NAME_LEN);    }
void configSetMqttServer    (const char* v) { safeCopy(s_config.mqttServer,     v, CFG_MQTT_SERVER_LEN); }
void configSetMqttTopic     (const char* v) { safeCopy(s_config.mqttTopic,      v, CFG_MQTT_TOPIC_LEN);  }
void configSetMaxChargeSoc(uint8_t v) {
    s_config.maxChargeSoc = (v < 1) ? 1 : (v > 100) ? 100 : v;
}
void configSetSocLimitEnabled(bool v)    { s_config.socLimitEnabled = v; }




// ═══════════════════════════════════════════════════════════════════════════════
// Public: debug
// ═══════════════════════════════════════════════════════════════════════════════

void configPrint() {
    Serial.println("\n========== CONFIG ==========");
    Serial.printf("  valid             : %s\n",  s_valid ? "YES" : "NO (defaults)");
    Serial.printf("  wifi ssid         : %s\n",  s_config.wifiSsid);
    Serial.printf("  wifi password     : %s\n",  "********");
    Serial.printf("  bms device        : %s\n",  s_config.bmsDeviceName);
    Serial.printf("  mqtt server       : %s\n",  s_config.mqttServer);
    Serial.printf("  mqtt topic        : %s\n",  s_config.mqttTopic);
    Serial.printf("  max charge SOC    : %d %%\n", s_config.maxChargeSoc);
    Serial.printf("  SOC limit active  : %s\n",  s_config.socLimitEnabled ? "YES" : "NO");
    Serial.println("============================\n");
}

