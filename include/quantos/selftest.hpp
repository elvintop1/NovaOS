#pragma once

#include <stdint.h>
#include <string_view>

namespace quantos::selftest {
struct Summary {
	uint32_t passed;
	uint32_t failed;
};

Summary run(std::string_view suite);
}
