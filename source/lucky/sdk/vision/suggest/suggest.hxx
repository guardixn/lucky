#pragma once

#include <cstdint>

namespace lucky
{
	struct board_box_t
	{
		int x	   = 0;
		int y	   = 0;
		int width  = 0;
		int height = 0;
		bool ok	   = false;
	};

	auto suggest_board( const std::uint8_t* bgra, int width, int height ) -> board_box_t;
}
