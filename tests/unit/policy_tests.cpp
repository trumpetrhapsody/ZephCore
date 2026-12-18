#include "test.h"
#include <BatteryTxPolicy.h>
#include <BatteryShutdownPolicy.h>
#include <RoutingPolicy.h>
#include <OffgridPolicy.h>
#include <RateLimiter.h>
#include <mesh/Maintenance.h>
using namespace mesh;

TEST(reply_routes, "UNIT-POLICY-001", "Reply routing and scope truth tables") {
    const ReplyRoute routes[] = {REPLY_ROUTE_FLOOD, REPLY_ROUTE_DIRECT_OUT_PATH,
        REPLY_ROUTE_DIRECT_SUPPLIED, REPLY_ROUTE_DIRECT_SUPPLIED,
        REPLY_ROUTE_PATH_RETURN, REPLY_ROUTE_PATH_RETURN, REPLY_ROUTE_PATH_RETURN, REPLY_ROUTE_PATH_RETURN};
    const ReplyScope scopes[] = {REPLY_SCOPE_NONE, REPLY_SCOPE_DEFAULT, REPLY_SCOPE_NONE,
        REPLY_SCOPE_NONE, REPLY_SCOPE_REQUEST, REPLY_SCOPE_REQUEST, REPLY_SCOPE_REQUEST, REPLY_SCOPE_REQUEST};
    for (int bits = 0; bits < 8; ++bits) {
        CHECK(chooseReplyRoute(bits & 4, bits & 2, bits & 1) == routes[bits]);
        CHECK(chooseReplyScope(bits & 4, bits & 2, bits & 1) == scopes[bits]);
    }
}
TEST(hop_limits, "UNIT-POLICY-002", "Scoped unscoped and advert hop boundaries") {
    Packet p;
    p.transport_codes[0] = 0x1234; p.transport_codes[1] = 0;
    for (uint8_t route : {ROUTE_TYPE_FLOOD, ROUTE_TYPE_TRANSPORT_FLOOD}) {
        for (uint8_t type : {PAYLOAD_TYPE_ADVERT, PAYLOAD_TYPE_TXT_MSG}) {
            p.header = route | (type << 2);
            unsigned limit = type == PAYLOAD_TYPE_ADVERT ? 2 : (route == ROUTE_TYPE_FLOOD ? 3 : 5);
            for (unsigned hops = 0; hops <= 6; ++hops) {
                p.setPathHashSizeAndCount(3, hops);
                CHECK(isFloodHopLimitExceeded(&p, 5, 3, 2) == (hops >= limit));
            }
        }
    }
    p.header = ROUTE_TYPE_FLOOD; p.path_len = 0;
    CHECK(isFloodHopLimitExceeded(&p, 5, 0, 2));
}
TEST(code_zero_unscoped, "UNIT-POLICY-003", "Transport flood with code 0 is un-scoped, other codes and routes are not") {
    Packet p;
    p.transport_codes[1] = 0x5678;
    for (uint16_t code : {0x0000, 0x0001, 0xFFFE}) {
        p.transport_codes[0] = code;
        p.header = ROUTE_TYPE_TRANSPORT_FLOOD | (PAYLOAD_TYPE_TXT_MSG << 2);
        CHECK(isUnscopedFlood(&p) == (code == 0));
        p.setPathHashSizeAndCount(1, 3);
        CHECK(isFloodHopLimitExceeded(&p, 5, 3, 2) == (code == 0));
        p.setPathHashSizeAndCount(1, 0);
        CHECK(isFloodHopLimitExceeded(&p, 5, 0, 2) == (code == 0));
        p.header = ROUTE_TYPE_TRANSPORT_DIRECT | (PAYLOAD_TYPE_TXT_MSG << 2);
        CHECK(!isUnscopedFlood(&p));
        p.header = ROUTE_TYPE_FLOOD | (PAYLOAD_TYPE_TXT_MSG << 2);
        CHECK(isUnscopedFlood(&p));
        p.header = ROUTE_TYPE_DIRECT | (PAYLOAD_TYPE_TXT_MSG << 2);
        CHECK(!isUnscopedFlood(&p));
    }
}
TEST(rate_window, "UNIT-RATE-001", "Rate window threshold expiry and reset") {
    RateLimiter limiter(2, 10);
    CHECK(limiter.allow(100)); CHECK(limiter.allow(101));
    CHECK(!limiter.allow(109)); CHECK(limiter.allow(110));
    CHECK(limiter.allow(111)); CHECK(!limiter.allow(112));
    limiter.reset(); CHECK(limiter.allow(113)); CHECK(limiter.allow(114));
    CHECK(!limiter.allow(115));
}
TEST(maintenance_wrap, "UNIT-TIME-001", "Maintenance deadlines across uint32 wrap") {
    CHECK(maintenanceUntil(100, 101) == 1);
    CHECK(maintenanceUntil(100, 100) == 0);
    CHECK(maintenanceUntil(100, 99) == 0);
    CHECK(maintenanceUntil(0xFFFFFFF0u, 0x10u) == 32);
    CHECK(maintenanceUntil(0x10u, 0xFFFFFFF0u) == 0);
    CHECK(maintenanceSooner(MAINTENANCE_IDLE, 32) == 32);
    CHECK(maintenanceSooner(0, MAINTENANCE_IDLE) == 0);
}

namespace {
NodePrefs offgridPrefs(float freq, uint8_t repeat = 0, float home = 0.0f) {
    NodePrefs p{};
    p.freq = freq; p.bw = 62.5f; p.sf = 7; p.cr = 5; p.tx_power_dbm = 22;
    p.client_repeat = repeat; p.offgrid_home_freq = home;
    return p;
}
}  // namespace

TEST(offgrid_freq_pick, "UNIT-OFFGRID-001", "Off-grid frequency: the three allowed, nearest per band, none above sub-GHz") {
    CHECK(isOffgridFreq(433.0f) && isOffgridFreq(869.495f) && isOffgridFreq(918.0f));
    CHECK(!isOffgridFreq(869.618f) && !isOffgridFreq(869.494f) && !isOffgridFreq(910.525f));
    CHECK(isOffgridFreqKhz(869495) && !isOffgridFreqKhz(869496));
    CHECK(nearestOffgridFreqKhz(869.618f) == 869495);
    CHECK(nearestOffgridFreqKhz(868.1f) == 869495);
    CHECK(nearestOffgridFreqKhz(910.525f) == 918000);
    CHECK(nearestOffgridFreqKhz(927.875f) == 918000);
    CHECK(nearestOffgridFreqKhz(433.875f) == 433000);
    CHECK(nearestOffgridFreqKhz(150.0f) == 433000);
    CHECK(nearestOffgridFreqKhz(869.495f) == 869495);
    CHECK(nearestOffgridFreqKhz(2445.0f) == 0);
    CHECK(nearestOffgridFreqKhz(0.0f) == 0);
}
TEST(offgrid_toggle, "UNIT-OFFGRID-002", "Off-grid toggle: to the off-grid frequency and back, preset otherwise untouched") {
    NodePrefs p = offgridPrefs(869.618f);
    CHECK(!offgridActive(p));
    CHECK(offgridSet(p, true) == OFFGRID_RETUNED);
    CHECK(offgridActive(p) && p.freq == 869.495f && p.offgrid_home_freq == 869.618f);
    CHECK(p.bw == 62.5f && p.sf == 7 && p.cr == 5 && p.tx_power_dbm == 22);
    CHECK(offgridSet(p, true) == OFFGRID_UNCHANGED);
    CHECK(offgridSet(p, false) == OFFGRID_RETUNED);
    CHECK(!offgridActive(p) && p.freq == 869.618f && p.offgrid_home_freq == 0.0f && p.client_repeat == 0);
    CHECK(offgridSet(p, false) == OFFGRID_UNCHANGED);

    // Already on an off-grid frequency (the app left it there): flag only, both ways.
    p = offgridPrefs(918.0f);
    CHECK(offgridSet(p, true) == OFFGRID_SET);
    CHECK(offgridActive(p) && p.freq == 918.0f && p.offgrid_home_freq == 0.0f);
    CHECK(offgridSet(p, false) == OFFGRID_SET);
    CHECK(!offgridActive(p) && p.freq == 918.0f);

    // No off-grid frequency on 2.4 GHz: refused, nothing changes.
    p = offgridPrefs(2445.0f);
    CHECK(offgridSet(p, true) == OFFGRID_NO_BAND);
    CHECK(p.client_repeat == 0 && p.freq == 2445.0f && p.offgrid_home_freq == 0.0f);
}
TEST(offgrid_normalize, "UNIT-OFFGRID-003", "Off-grid: a repeat flag on a mesh frequency is dropped, app and CLI edits drop the home frequency") {
    // What the pre-1.17.8 device toggle left behind.
    NodePrefs p = offgridPrefs(869.618f, 1);
    CHECK(!offgridActive(p));
    CHECK(offgridNormalize(p) && p.client_repeat == 0 && p.freq == 869.618f);
    CHECK(!offgridNormalize(p));
    // Off-grid mode on is left alone, home frequency included.
    p = offgridPrefs(869.495f, 1, 869.618f);
    CHECK(!offgridNormalize(p) && offgridActive(p) && p.offgrid_home_freq == 869.618f);
    // The app turned repeat off and stayed on the off-grid frequency.
    p = offgridPrefs(869.495f, 0, 869.618f);
    offgridFreqEdited(p);
    CHECK(p.offgrid_home_freq == 0.0f && p.freq == 869.495f && p.client_repeat == 0);
    // The app moved to another off-grid frequency with repeat on: stays on, home gone.
    p = offgridPrefs(433.0f, 1, 869.618f);
    offgridFreqEdited(p);
    CHECK(offgridActive(p) && p.offgrid_home_freq == 0.0f);
    CHECK(offgridSet(p, false) == OFFGRID_SET && p.freq == 433.0f);
    // The CLI set a mesh frequency while off-grid mode was on: off, and nothing to return to.
    p = offgridPrefs(868.0f, 1, 869.618f);
    offgridFreqEdited(p);
    CHECK(p.client_repeat == 0 && p.offgrid_home_freq == 0.0f && p.freq == 868.0f);
}

TEST(battery_tx_limit, "UNIT-POLICY-BATTERY-001", "Battery TX cap confirms crossings and preserves lower power requests") {
    BatteryTxPolicy policy;
    policy.sample(3900, 3700, 150);
    CHECK(!policy.derated());
    policy.sample(3700, 3700, 150);
    policy.sample(3690, 3700, 150);
    policy.sample(3701, 3700, 150);
    CHECK(!policy.derated());
    for (int i = 0; i < 3; ++i) policy.sample(3700, 3700, 150);
    CHECK(policy.derated());
    CHECK(BatteryTxPolicy::limit(22, 13) == 13);
    CHECK(BatteryTxPolicy::limit(10, 13) == 10);
    policy.sample(3850, 3700, 150);
    policy.sample(0, 3700, 150);
    policy.sample(3850, 3700, 150);
    policy.sample(3850, 3700, 150);
    CHECK(policy.derated());
    policy.sample(3850, 3700, 150);
    CHECK(!policy.derated());
}

TEST(battery_tx_start, "UNIT-POLICY-BATTERY-002", "Derating starts conservatively and validates settings") {
    BatteryTxPolicy policy;
    policy.sample(3800, 3700, 150);
    CHECK(policy.derated());
    policy.sample(0, 0, 150);
    CHECK(!policy.derated());
    policy.sample(0, 3700, 150);
    CHECK(policy.derated());
    CHECK(BatteryTxPolicy::validSettings(3700, 150, 13));
    CHECK(BatteryTxPolicy::validSettings(0, 150, 13));
    CHECK(!BatteryTxPolicy::validSettings(3700, 0, 13));
    CHECK(!BatteryTxPolicy::validSettings(4900, 150, 13));
    CHECK(!BatteryTxPolicy::validSettings(3700, 150, 31));
}

TEST(battery_shutdown, "UNIT-POLICY-BATTERY-003", "Shutdown confirms low voltage and excludes external power and invalid samples") {
    BatteryShutdownPolicy policy;
    CHECK(!policy.shouldShutDown(3399, 0, false));
    CHECK(!policy.shouldShutDown(3399, 3400, false));
    CHECK(!policy.shouldShutDown(3399, 3400, false));
    CHECK(!policy.shouldShutDown(3399, 3400, true));
    CHECK(!policy.shouldShutDown(3399, 3400, false));
    CHECK(!policy.shouldShutDown(0, 3400, false));
    CHECK(!policy.shouldShutDown(3400, 3400, false));
    CHECK(!policy.shouldShutDown(3399, 3400, false));
    CHECK(!policy.shouldShutDown(3399, 3400, false));
    CHECK(policy.shouldShutDown(3399, 3400, false));
}

TEST(battery_recovery, "UNIT-POLICY-BATTERY-004", "Recovery confirms hysteresis and boot guards against voltage falling again") {
    BatteryShutdownPolicy recovery;
    CHECK(!recovery.recovered(3499, 3500));
    CHECK(!recovery.recovered(3500, 3500));
    CHECK(!recovery.recovered(3500, 3500));
    CHECK(!recovery.recovered(4301, 3500));
    CHECK(!recovery.recovered(3500, 3500));
    CHECK(!recovery.recovered(3500, 3500));
    CHECK(recovery.recovered(3500, 3500));
    CHECK(BatteryShutdownPolicy::bootNeedsSleep(3499, 3400, 100, true, false));
    CHECK(!BatteryShutdownPolicy::bootNeedsSleep(3500, 3400, 100, true, false));
    CHECK(!BatteryShutdownPolicy::bootNeedsSleep(3499, 3400, 100, false, false));
    CHECK(BatteryShutdownPolicy::bootNeedsSleep(3399, 3400, 100, false, false));
    CHECK(!BatteryShutdownPolicy::bootNeedsSleep(3399, 3400, 100, false, true));
    CHECK(!BatteryShutdownPolicy::validSettings(4200, 150));
}
