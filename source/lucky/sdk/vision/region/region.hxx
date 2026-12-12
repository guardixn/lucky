#pragma once

#include <optional>

namespace lucky
{
	struct rect_t
	{
		int x	   = 0;
		int y	   = 0;
		int width  = 0;
		int height = 0;
	};

	auto place_bounds( void* instance, rect_t current ) -> std::optional< rect_t >;
}
