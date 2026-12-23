// ============================================================================
// tests/unit/crash_context_test.cpp -- the crash log's "Context:" line
// ============================================================================
#include "unit.h"

#include "crash_context.h"

#include <cstring>
#include <string>

UNIT_TEST(crash_context_keeps_the_last_note_and_cuts_a_long_one) {
    CrashContext::Note("");
    CHECK(!CrashContext::Has());

    CrashContext::Note("spot 3 of Template\\Woodcutter.rsc");
    CHECK(CrashContext::Has());
    CHECK(std::string(CrashContext::Text()) == "spot 3 of Template\\Woodcutter.rsc");

    CrashContext::Note("second");
    CHECK(std::string(CrashContext::Text()) == "second");

    const std::string longText(2 * CrashContext::kCapacity, 'x');
    CrashContext::Note(longText.c_str());
    CHECK(std::strlen(CrashContext::Text()) == CrashContext::kCapacity - 1);

    CrashContext::Note("");
}
