#include "soc_limiter.h"
#include "jbd_bms.h"
#include "config_store.h"

// ─── State ────────────────────────────────────────────────────────────────────
static SocLimiterState s_state       = SocLimiterState::WAITING_FOR_BMS;
static uint32_t        s_lastCheckMs = 0;
static bool            s_fetCutByUs  = false;

// ─── Helpers ──────────────────────────────────────────────────────────────────
static uint8_t threshold() { return configGetMaxChargeSoc(); }
static uint8_t resumeAt()  {
    int r = (int)threshold() - SOC_LIMITER_HYSTERESIS_PCT;
    return (r < 1) ? 1 : (uint8_t)r;
}
static bool chargeFetIsOn() {
    return (bmsGetData().basic.fetStatus & 0x01) != 0;
}

// ─── Core logic ───────────────────────────────────────────────────────────────
static void evaluate() {
    if (!bmsIsDataValid()) {
        s_state = SocLimiterState::WAITING_FOR_BMS;
        return;
    }
    if (!configGetSocLimitEnabled()) {
        s_fetCutByUs = false;
        s_state      = SocLimiterState::LIMITER_DISABLED;
        return;
    }

    uint8_t soc = bmsGetSOC();

    if (s_fetCutByUs) {
        // ── LIMITING ─────────────────────────────────────────────────────────
        if (chargeFetIsOn()) {
            // FET was re-enabled externally — auto-suspend the limiter
            Serial.printf("[SOC LIM] Charge FET re-enabled externally"
                          "  SOC=%d%% — limiter suspended, disable and re-enable to resume\n", soc);
            s_fetCutByUs = false;
            configSetSocLimitEnabled(false);
            configSave();
            s_state = SocLimiterState::LIMITER_DISABLED;
        } else {
            // SOC dropped back below resume threshold — ready for next charge
            if (soc <= resumeAt()) {
                Serial.printf("[SOC LIM] SOC back below resume threshold"
                              "  SOC=%d%%  resume_at=%d%%  — ready to monitor\n",
                              soc, resumeAt());
                s_fetCutByUs = false;
                s_state      = SocLimiterState::MONITORING;
            } else {
                s_state = SocLimiterState::LIMITING;
            }
        }
    } else {
        // ── MONITORING ───────────────────────────────────────────────────────
        if (soc >= threshold()) {
            Serial.printf("[SOC LIM] SOC limit reached – cutting charge FET"
                          "  SOC=%d%%  limit=%d%%\n", soc, threshold());
            bmsSetChargeFet(false);
            s_fetCutByUs = true;
            s_state      = SocLimiterState::LIMITING;
        } else {
            s_state = SocLimiterState::MONITORING;
        }
    }
}

// ─── Public API ───────────────────────────────────────────────────────────────

void socLimiterInit() {
    s_fetCutByUs  = false;
    s_lastCheckMs = 0;
    s_state       = SocLimiterState::WAITING_FOR_BMS;
    Serial.printf("[SOC LIM] Init  limit=%s  max=%d%%"
                  "  hysteresis=%d%%  resume_at=%d%%  interval=%dms\n",
        configGetSocLimitEnabled() ? "ENABLED" : "DISABLED",
        threshold(), SOC_LIMITER_HYSTERESIS_PCT, resumeAt(),
        SOC_LIMITER_CHECK_INTERVAL_MS);
}

void socLimiterTask() {
    uint32_t now = millis();
    if (now - s_lastCheckMs < SOC_LIMITER_CHECK_INTERVAL_MS) return;
    s_lastCheckMs = now;
    evaluate();
}

void socLimiterApplyConfig() {
    Serial.printf("[SOC LIM] Config updated  limit=%s  max=%d%%\n",
        configGetSocLimitEnabled() ? "ENABLED" : "DISABLED", threshold());
    s_fetCutByUs = false;   // fresh start on any config change
    evaluate();             // cuts FET immediately if SOC >= threshold

    // When enabling the limiter with SOC below threshold,
    // restore the charge FET so charging can actually proceed.
    if (configGetSocLimitEnabled()
            && s_state == SocLimiterState::MONITORING
            && !chargeFetIsOn()) {
        Serial.printf("[SOC LIM] Limiter enabled, SOC below threshold"
                      " – enabling charge FET  SOC=%d%%  limit=%d%%\n",
                      bmsGetSOC(), threshold());
        bmsSetChargeFet(true);
    }

    s_lastCheckMs = millis();
}


// Kept for API compatibility — now just clears fetCutByUs and lets
// the external-FET-change detection in evaluate() handle the rest.
void socLimiterSetManualOverride() {
    if (configGetSocLimitEnabled()) {
        Serial.println("[SOC LIM] Manual FET control – disabling limiter");
        configSetSocLimitEnabled(false);
        configSave();
    }
    s_fetCutByUs = false;
    s_state      = SocLimiterState::LIMITER_DISABLED;
}

bool            socLimiterIsManualOverride()  { return false; }  // no longer used
SocLimiterState socLimiterGetState()          { return s_state; }
bool            socLimiterIsLimiting()        { return s_state == SocLimiterState::LIMITING; }
uint8_t         socLimiterGetThreshold()      { return threshold(); }
uint8_t         socLimiterGetResumeAt()       { return resumeAt(); }

void socLimiterPrint() {
    const char* st[] = {"DISABLED","MONITORING","LIMITING","WAITING_FOR_BMS"};
    Serial.println("\n======= SOC LIMITER =======");
    Serial.printf("  State      : %s\n", st[(int)s_state]);
    Serial.printf("  Feature    : %s\n",
        configGetSocLimitEnabled() ? "ENABLED" : "DISABLED");
    Serial.printf("  Threshold  : %d%%\n", threshold());
    Serial.printf("  Resume at  : %d%%\n", resumeAt());
    Serial.printf("  Cut by us  : %s\n", s_fetCutByUs ? "YES" : "NO");
    if (bmsIsDataValid())
        Serial.printf("  Current SOC: %d%%\n", bmsGetSOC());
    Serial.println("===========================\n");
}
