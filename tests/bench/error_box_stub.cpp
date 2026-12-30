// tests/bench/error_box_stub.cpp -- the message box of System::Error: a harness that gets there has failed
#include "platform_window.h"

#include <cstdio>
#include <cstdlib>

namespace Platform::Window {

void ShowErrorMessage(const uint16_t* textUtf16, const uint16_t*) {
    for (; *textUtf16 != 0; ++textUtf16) {
        std::fputc(*textUtf16 < 0x80 ? static_cast<char>(*textUtf16) : '?', stderr);
    }
    std::fputc('\n', stderr);
    std::abort();
}

}  // namespace Platform::Window
