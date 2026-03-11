#include "soc_limiter.h"
#include "jbd_bms.h"
#include "config_store.h"

static SocLimiterState s_state         = SocLimiterState::WAITING_FOR_BMS;
static uint32_t        s_lastCheckMs   = 0;
static bool            s_fetCutByUs    = false;  // we turned FET OFF
static bool            s_fetOnByUs     = false;  // we turned FET ON (after restore)
static bool            s_manualOverride = false;  // user manually set a FET

static uint8_t threshold() { return configGetMaxChargeSoc(); }
static uint8_t resumeAt()  {
    int r = (int)threshold() - SOC_LIMITER_HYSTERESIS_PCT;
    return (r < 1) ? 1 : (uint8_t)r;
}

static bool chargeFetIsOn() {
    return (bmsGetData().basic.fetStatus & 0x01) != 0;
}

static void cutCharge() {
    Serial.printf("[SOC LIM] Cutting charge FET  SOC=%d%%  limit=%d%%\n",
                  bmsGetSOC(), threshold());
    bmsSetChargeFet(false);
    s_fetCutByUs = true;
    s_fetOnByUs  = false;
}

static void restoreCharge() {
    Serial.printf("[SOC LIM] Restoring charge FET  SOC=%d%%  resume_at=%d%%\n",
                  bmsGetSOC(), resumeAt());
    bmsSetChargeFet(true);
    s_fetCutByUs = false;
    s_fetOnByUs  = true;
}

static void evaluate() {
    if (!bmsIsDataValid()) {
        s_state = SocLimiterState::WAITING_FOR_BMS;
        return;
    }

    // Manual override: user took direct control — stand aside
    if (s_manualOverride) {
        s_state = SocLimiterState::LIMITER_DISABLED;
        return;
    }

    if (!configGetSocLimitEnabled()) {
        if (s_fetCutByUs) {
            Serial.println("[SOC LIM] Feature disabled – restoring charge FET");
            restoreCharge();
        }
        s_fetOnByUs = false;
        s_state = SocLimiterState::LIMITER_DISABLED;
        return;
    }

    uint8_t soc = bmsGetSOC();

    if (!s_fetCutByUs) {
        // ── MONITORING / CHARGING state ───────────────────────────────────────
        if (soc >= threshold()) {
            cutCharge();
            s_state = SocLimiterState::LIMITING;
        } else {
            // Re-enforce FET ON if we previously set it and BMS silently turned it off
            if (s_fetOnByUs && !chargeFetIsOn()) {
                Serial.printf("[SOC LIM] Charge FET was disabled externally "
                              "after restore – re-enabling  SOC=%d%%\n", soc);
                bmsSetChargeFet(true);
            }
            s_state = SocLimiterState::MONITORING;
        }
    } else {
        // ── LIMITING state ────────────────────────────────────────────────────
        if (soc <= resumeAt()) {
            restoreCharge();
            s_state = SocLimiterState::MONITORING;
        } else {
            // Re-enforce FET OFF if BMS silently re-enabled it
            if (chargeFetIsOn()) {
                Serial.printf("[SOC LIM] Charge FET was re-enabled externally "
                              "– re-cutting  SOC=%d%%  limit=%d%%\n",
                              soc, threshold());
                bmsSetChargeFet(false);
            }
            s_state = SocLimiterState::LIMITING;
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────

void socLimiterInit() {
    s_fetCutByUs     = false;
    s_fetOnByUs      = false;
    s_manualOverride = false;
    s_lastCheckMs    = 0;
    s_state          = SocLimiterState::WAITING_FOR_BMS;
    Serial.printf("[SOC LIM] Init  limit=%s  max=%d%%  hysteresis=%d%%"
                  "  resume_at=%d%%  interval=%dms\n",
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
    // Re-enabling the limiter clears any manual override
    s_manualOverride = false;
    Serial.printf("[SOC LIM] Config updated  limit=%s  max=%d%%  override cleared\n",
        configGetSocLimitEnabled() ? "ENABLED" : "DISABLED", threshold());
    evaluate();
    s_lastCheckMs = millis();
}

void socLimiterSetManualOverride() {
    if (!s_manualOverride) {
        Serial.println("[SOC LIM] Manual FET control detected – limiter suspended");
        Serial.println("[SOC LIM]   Re-enable the limiter toggle to resume");
    }
    s_manualOverride = true;
    s_fetCutByUs     = false;
    s_fetOnByUs      = false;
    s_state          = SocLimiterState::LIMITER_DISABLED;
}

bool socLimiterIsManualOverride() { return s_manualOverride; }

SocLimiterState socLimiterGetState()  { return s_state; }
bool            socLimiterIsLimiting(){ return s_state == SocLimiterState::LIMITING; }
uint8_t         socLimiterGetThreshold(){ return threshold(); }
uint8_t         socLimiterGetResumeAt() { return resumeAt(); }

void socLimiterPrint() {
    const char* st[] = {"DISABLED","MONITORING","LIMITING","WAITING_FOR_BMS"};
    Serial.println("\n======= SOC LIMITER =======");
    Serial.printf("  State         : %s%s\n", st[(int)s_state],
        s_manualOverride ? " (MANUAL OVERRIDE)" : "");
    Serial.printf("  Feature       : %s\n",
        configGetSocLimitEnabled() ? "ENABLED" : "DISABLED");
    Serial.printf("  Threshold     : %d%%\n", threshold());
    Serial.printf("  Resume at     : %d%%\n", resumeAt());
    Serial.printf("  FET cut by us : %s\n", s_fetCutByUs ? "YES" : "NO");
    Serial.printf("  FET on by us  : %s\n", s_fetOnByUs  ? "YES" : "NO");
    if (bmsIsDataValid())
        Serial.printf("  Current SOC   : %d%%\n", bmsGetSOC());
    Serial.println("===========================\n");
}
