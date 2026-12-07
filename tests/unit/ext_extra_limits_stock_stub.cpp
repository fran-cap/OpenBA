// The unit build links statusbarui.cpp (statusbar_icon_race_test.cpp), which reads the extra limits' stock
// through Ext::ExtraLimits::StockOf. The real one lives in src/ext/extra_limits/runtime.cpp (the game's
// town), which the unit build does not link: there is no town here, so the stock is 0.
#include "ext/extra_limits/extra_limits.h"

namespace Ext {
namespace ExtraLimits {
int32_t StockOf(int) {
    return 0;
}
void StatusBarExtras(UI::DialogController*, bool) {
}
}  // namespace ExtraLimits
}  // namespace Ext
