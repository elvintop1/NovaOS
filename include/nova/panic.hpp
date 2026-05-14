#pragma once

#include <string_view>

namespace nova {
[[noreturn]] void panic(std::string_view message);
}

