#pragma once

#include <string_view>

namespace quantos {
[[noreturn]] void panic(std::string_view message);
}

