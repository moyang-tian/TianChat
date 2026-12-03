#include "ConfigMgr.h"

int main() {
    auto& config = ConfigMgr::Inst();
    // Test the real reader while checking values without printing them.
    if (config.GetValue("SelfServer", "Name") != "test-node") return 1;
    if (config.GetValue("Redis", "Passwd") != "FAKE_CONFIG_SENTINEL_7819") return 2;
    return 0;
}
