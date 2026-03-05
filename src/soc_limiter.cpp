#include "soc_limiter.h"
#include "jbd_bms.h"
#include "config_store.h"

// ─── Internal state ───────────────────────────────────────────────────────────
static SocLimiterState s_state        = SocLimiterState::WAITING_FOR_BMS;
static uint32_t        s_lastCheckMs  = 0;
static bool            s_fetCutByUs   = false;  // true if WE turned the FET off

// ─── Helpers ──────────────────────────────────────────────────────────────────
static uint8_t threshold() { return configGetMaxChargeSoc(); }
static uint8_t resumeAt()  {
    int r = (int)threshold() - SOC_LIMITER_HYSTERESIS_PCT;
    return (r < 1) ? 1 : (uint8_t)r;
}

static void cutCharge() {
    if (!s_fetCutByUs) {
        Serial.printf("[SOC LIM] SOC limit reached – disabling charge FET  "
                      "(SOC=%d%%  limit=%d%%)\n",
                      bmsGetSOC(), threshold());
        bmsSetChargeFet(false);
        s_fetCutByUs = true;
    }
}

static void restoreCharge() {
    if (s_fetCutByUs) {
        Serial.printf("[SOC LIM] SOC back below resume threshold – "
                      "re-enabling charge FET  (SOC=%d%%  resume_at=%d%%)\n",
                      bmsGetSOC(), resumeAt());
        bmsSetChargeFet(true);
        s_fetCutByUs = false;
    }
}

// ─── Main evaluation (called every check interval) ───────────────────────────
static void evaluate() {
    if (!bmsIsDataValid()) {
        s_state = SocLimiterState::WAITING_FOR_BMS;
        return;
    }

    if (!configGetSocLimitEnabled()) {
        // Feature just turned off – make sure FET is restored
        if (s_fetCutByUs) {
            Serial.println("[SOC LIM] Feature disabled – restoring charge FET");
            restoreCharge();
        }
        s_state = SocLimiterState::LIMITER_DISABLED;
        return;
    }

    uint8_t soc = bmsGetSOC();

    if (!s_fetCutByUs) {
        // Currently allowing charge – cut if at/above threshold
        if (soc >= threshold()) {
            cutCharge();
            s_state = SocLimiterState::LIMITING;
        } else {
            s_state = SocLimiterState::MONITORING;
        }
    } else {
        // FET is cut – restore only when SOC drops below the resume level
        if (soc <= resumeAt()) {
            restoreCharge();
            s_state = SocLimiterState::MONITORING;
        } else {
            s_state = SocLimiterState::LIMITING;   // still limiting
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
// Public: init / task
// ═══════════════════════════════════════════════════════════════════════════════

void socLimiterInit() {
    s_fetCutByUs  = false;
    s_lastCheckMs = 0;
    s_state       = SocLimiterState::WAITING_FOR_BMS;

    Serial.printf("[SOC LIM] Init  limit=%s  max=%d%%  hysteresis=%d%%  "
                  "resume_at=%d%%  interval=%dms\n",
                  configGetSocLimitEnabled() ? "ENABLED" : "DISABLED",
                  threshold(),
                  SOC_LIMITER_HYSTERESIS_PCT,
                  resumeAt(),
                  SOC_LIMITER_CHECK_INTERVAL_MS);
}

void socLimiterTask() {
    uint32_t now = millis();
    if (now - s_lastCheckMs < SOC_LIMITER_CHECK_INTERVAL_MS) return;
    s_lastCheckMs = now;
    evaluate();
}

// ═══════════════════════════════════════════════════════════════════════════════
// Public: API
// ═══════════════════════════════════════════════════════════════════════════════

SocLimiterState socLimiterGetState()    { return s_state; }
bool            socLimiterIsLimiting()  { return s_state == SocLimiterState::LIMITING; }
uint8_t         socLimiterGetThreshold(){ return threshold(); }
uint8_t         socLimiterGetResumeAt() { return resumeAt(); }

void socLimiterApplyConfig() {
    Serial.printf("[SOC LIM] Config updated – re-evaluating  "
                  "limit=%s  max=%d%%\n",
                  configGetSocLimitEnabled() ? "ENABLED" : "DISABLED",
                  threshold());
    evaluate();   // immediate, outside normal interval
    s_lastCheckMs = millis();
}

void socLimiterPrint() {
    const char* stateStr[] = { "DISABLED", "MONITORING", "LIMITING", "WAITING_FOR_BMS" };
    Serial.println("\n======= SOC LIMITER =======");
    Serial.printf("  State         : %s\n", stateStr[(int)s_state]);
    Serial.printf("  Feature       : %s\n", configGetSocLimitEnabled() ? "ENABLED" : "DISABLED");
    Serial.printf("  Threshold     : %d %%\n", threshold());
    Serial.printf("  Resume at     : %d %%\n", resumeAt());
    Serial.printf("  FET cut by us : %s\n", s_fetCutByUs ? "YES" : "NO");
    if (bmsIsDataValid())
        Serial.printf("  Current SOC   : %d %%\n", bmsGetSOC());
    Serial.println("===========================\n");
}
