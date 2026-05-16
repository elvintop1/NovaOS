#include "quantos/runtime.hpp"

namespace quantos::runtime {
namespace {
using Constructor = void (*)();
}

extern "C" Constructor init_array_start[];
extern "C" Constructor init_array_end[];

void initialize()
{
	for (Constructor* constructor = init_array_start; constructor != init_array_end; ++constructor) {
		(*constructor)();
	}
}
}

