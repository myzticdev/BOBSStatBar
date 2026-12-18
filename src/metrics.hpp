#pragma once
#include <cstdint>

namespace sbplus {
struct Counts {
    uint32_t missed = 0;
    uint32_t total = 0;
    double percent() const { return total ? 100.0 * missed / total : 0.0; }
};
class Counter {
    Counts baseline{};
    bool initialized = false;
public:
    void reset() { initialized = false; }
    Counts update(uint32_t missed, uint32_t total) {
        if (!initialized || missed < baseline.missed || total < baseline.total) {
            baseline = {missed, total};
            initialized = true;
        }
        return {missed - baseline.missed, total - baseline.total};
    }
};
enum class Level { Normal, Warning, Danger };
inline Level lagLevel(double percent) {
    return percent >= 1.0 ? Level::Danger : percent > 0.0 ? Level::Warning : Level::Normal;
}
inline Level renderLevel(double ms, double budget) {
    return budget <= 0 ? Level::Normal : ms >= budget ? Level::Danger :
           ms >= budget * .75 ? Level::Warning : Level::Normal;
}
inline Level diskLevel(uint64_t bytes) {
    constexpr uint64_t gb = 1024ULL * 1024 * 1024;
    return bytes < gb ? Level::Danger : bytes < 5 * gb ? Level::Warning : Level::Normal;
}
}
