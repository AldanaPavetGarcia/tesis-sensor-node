#include <unity.h>

#include "PowerLogic.h"

using PowerLogic::BatteryState;

namespace {

// Mismos valores que AppConfig::BATTERY_THRESHOLDS.
constexpr PowerLogic::Thresholds kT{2.50F, 3.60F, 3.40F, 3.55F, 0.05F};

BatteryState next(BatteryState prev, float v) {
  return PowerLogic::nextState(prev, v, kT);
}

}  // namespace

// enum class no se convierte solo a int, que es lo que compara Unity.
#define ASSERT_STATE(expected, actual) \
  TEST_ASSERT_EQUAL_INT(static_cast<int>(expected), static_cast<int>(actual))

void setUp() {}
void tearDown() {}

void test_states_from_unknown() {
  ASSERT_STATE(BatteryState::Ok, next(BatteryState::Unknown, 4.10F));
  ASSERT_STATE(BatteryState::Low, next(BatteryState::Unknown, 3.50F));
  ASSERT_STATE(BatteryState::Critical, next(BatteryState::Unknown, 3.35F));
}

void test_no_battery_is_unknown() {
  ASSERT_STATE(BatteryState::Unknown, next(BatteryState::Ok, 0.0F));
  ASSERT_STATE(BatteryState::Unknown, next(BatteryState::Critical, 0.4F));
  ASSERT_STATE(BatteryState::Unknown,
                    next(BatteryState::Ok, __builtin_nanf("")));
}

void test_low_needs_hysteresis_to_return_to_ok() {
  ASSERT_STATE(BatteryState::Low, next(BatteryState::Low, 3.62F));
  ASSERT_STATE(BatteryState::Ok, next(BatteryState::Low, 3.66F));
}

void test_critical_needs_recover_voltage() {
  // Una pila crítica que rebota apenas por encima de 3,40 V sigue crítica.
  ASSERT_STATE(BatteryState::Critical, next(BatteryState::Critical, 3.45F));
  ASSERT_STATE(BatteryState::Critical, next(BatteryState::Critical, 3.54F));
  ASSERT_STATE(BatteryState::Low, next(BatteryState::Critical, 3.56F));
  // Conectada al cargador: salta directo a ok.
  ASSERT_STATE(BatteryState::Ok, next(BatteryState::Critical, 4.05F));
}

void test_ok_drops_to_critical_directly() {
  ASSERT_STATE(BatteryState::Critical, next(BatteryState::Ok, 3.20F));
}

void test_percent_curve() {
  TEST_ASSERT_EQUAL_INT(0, PowerLogic::batteryPercent(2.9F));
  TEST_ASSERT_EQUAL_INT(0, PowerLogic::batteryPercent(__builtin_nanf("")));
  TEST_ASSERT_EQUAL_INT(45, PowerLogic::batteryPercent(3.70F));
  TEST_ASSERT_EQUAL_INT(100, PowerLogic::batteryPercent(4.20F));
  TEST_ASSERT_EQUAL_INT(100, PowerLogic::batteryPercent(4.35F));
  // Interpolación entre 3,60 V (25 %) y 3,70 V (45 %).
  TEST_ASSERT_EQUAL_INT(35, PowerLogic::batteryPercent(3.65F));
}

void test_percent_is_monotonic() {
  int previous = -1;
  for (int mv = 2900; mv <= 4300; mv += 5) {
    const int pct = PowerLogic::batteryPercent(mv / 1000.0F);
    TEST_ASSERT_TRUE(pct >= previous);
    TEST_ASSERT_TRUE(pct >= 0 && pct <= 100);
    previous = pct;
  }
}

void test_state_names_match_backend_contract() {
  TEST_ASSERT_EQUAL_STRING("ok", PowerLogic::stateName(BatteryState::Ok));
  TEST_ASSERT_EQUAL_STRING("low", PowerLogic::stateName(BatteryState::Low));
  TEST_ASSERT_EQUAL_STRING("critical",
                           PowerLogic::stateName(BatteryState::Critical));
  TEST_ASSERT_EQUAL_STRING("unknown",
                           PowerLogic::stateName(BatteryState::Unknown));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_states_from_unknown);
  RUN_TEST(test_no_battery_is_unknown);
  RUN_TEST(test_low_needs_hysteresis_to_return_to_ok);
  RUN_TEST(test_critical_needs_recover_voltage);
  RUN_TEST(test_ok_drops_to_critical_directly);
  RUN_TEST(test_percent_curve);
  RUN_TEST(test_percent_is_monotonic);
  RUN_TEST(test_state_names_match_backend_contract);
  return UNITY_END();
}
