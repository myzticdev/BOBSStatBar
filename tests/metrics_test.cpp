#include "../src/metrics.hpp"
#include <cassert>
#include <cmath>
int main() {
    sbplus::Counter c;
    assert(c.update(8, 200).total == 0);
    auto x = c.update(10, 400);
    assert(x.missed == 2 && x.total == 200 && std::abs(x.percent() - 1.0) < .00001);
    x = c.update(0, 0);
    assert(x.total == 0 && x.percent() == 0);
    x = c.update(1, 1000);
    assert(x.total == 1000 && x.missed == 1);
    c.reset();
    assert(c.update(2, 1010).total == 0);
    using sbplus::Level;
    assert(sbplus::lagLevel(0) == Level::Normal);
    assert(sbplus::lagLevel(.01) == Level::Warning);
    assert(sbplus::lagLevel(1) == Level::Danger);
    assert(sbplus::renderLevel(16.7, 16.6667) == Level::Danger);
    assert(sbplus::renderLevel(12.6, 16.6667) == Level::Warning);
    assert(sbplus::diskLevel(1024ULL * 1024 * 1024) == Level::Warning);
}
