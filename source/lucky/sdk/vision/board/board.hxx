#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace lucky
{
	constexpr int feature_side = 48;
	constexpr int feature_size = feature_side * feature_side;
	constexpr float change_mean = 10.f;

	struct patch_t
	{
		std::vector< float > feature;
		float variance = 0.f;
	};

	struct square_t
	{
		int x	   = 0;
		int y	   = 0;
		int width  = 0;
		int height = 0;
	};

	auto board_index( int row, int column, bool white_at_bottom ) -> int;
	auto square_at( int column, int row, int width, int height ) -> square_t;
	auto changed_squares( const std::uint8_t* left, const std::uint8_t* right, int width, int height, std::array< bool, 64 >& dirty ) -> int;
	auto sample_square( const unsigned char* bgra, int width, int height, int column, int row ) -> patch_t;
	auto normalize( std::vector< float >& feature ) -> void;
	auto dot( const std::vector< float >& left, const std::vector< float >& right ) -> float;
}
