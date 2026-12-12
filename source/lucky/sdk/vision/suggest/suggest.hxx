#pragma once

#include <cmath>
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

	inline auto fitted_box( const int x, const int y, const int width, const int height, const int image_w, const int image_h ) -> board_box_t
	{
		board_box_t box;

		if ( width < 64 || height < 64 || image_w < 64 || image_h < 64 )
			return box;

		if ( x < 0 || y < 0 || x + width > image_w || y + height > image_h )
			return box;

		const auto ratio = static_cast< float >( width ) / static_cast< float >( height );

		if ( std::fabs( 1.f - ratio ) > 0.05f )
			return box;

		box.x	   = x;
		box.y	   = y;
		box.width  = width;
		box.height = height;
		box.ok	   = true;
		return box;
	}

	auto suggest_board( const std::uint8_t* bgra, int width, int height ) -> board_box_t;
}
