#pragma once

#include <sdk/vision/templates/templates.hxx>
#include <utils/singleton/singleton.hxx>

#include <array>
#include <cstdint>
#include <filesystem>

namespace lucky
{
	class net_t : public singleton_t< net_t >
	{
	public:
		auto load( const std::filesystem::path& file ) -> bool;
		auto ready( ) const -> bool;

		auto classify( const std::uint8_t* bgra, int width, int height, const std::array< bool, 64 >& dirty, screen_t& screen ) -> bool;

	private:
		bool loaded = false;
	};
}
