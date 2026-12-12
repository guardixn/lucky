#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace lucky
{
	struct image_t
	{
		int width  = 0;
		int height = 0;
		std::vector< std::uint8_t > bgra;
	};

	struct window_t
	{
		void* handle = nullptr;
		std::string process;
		int origin_x = 0;
		int origin_y = 0;
		int width	 = 0;
		int height	 = 0;
	};

	struct shot_t
	{
		const std::uint8_t* bgra = nullptr;
		int width				 = 0;
		int height				 = 0;
		const std::uint8_t* window = nullptr;
		int window_w			 = 0;
		int window_h			 = 0;
		int inset_x				 = 0;
		int inset_y				 = 0;
		bool ok					 = false;
	};

	auto window_at( int x, int y ) -> window_t;
	auto window_bind( void* handle, const std::string& process ) -> window_t;
	auto window_find( const std::string& process ) -> window_t;
	auto capture_window( void* handle, int x, int y, int width, int height ) -> shot_t;
	auto capture( int x, int y, int width, int height ) -> std::optional< image_t >;
}
