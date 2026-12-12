#pragma once

#include <utils/singleton/singleton.hxx>

#include <array>
#include <filesystem>
#include <string>
#include <vector>

namespace lucky
{
	struct result_t
	{
		std::array< char, 64 > squares { };
		std::array< float, 64 > gaps { };
		float confidence = 0.f;
		bool ok			 = false;
	};

	struct screen_t
	{
		std::array< char, 64 > pieces { };
		std::array< float, 64 > gaps { };
		float confidence = 0.f;
		bool ok			 = false;
	};

	class templates_t : public singleton_t< templates_t >
	{
	public:
		auto load( const std::filesystem::path& directory ) -> bool;
		auto save( const std::filesystem::path& directory ) const -> bool;
		auto learn( const unsigned char* bgra, int width, int height, bool white_at_bottom, std::string& error ) -> bool;
		auto learn_opening( const unsigned char* bgra, int width, int height, bool& white_at_bottom, std::string& error ) -> bool;
		auto absorb( const unsigned char* bgra, int width, int height, const std::array< char, 64 >& squares, bool white_at_bottom ) -> bool;
		auto classify( const unsigned char* bgra, int width, int height ) const -> screen_t;
		auto match( const unsigned char* bgra, int width, int height, bool white_at_bottom ) const -> result_t;
		auto ready( ) const -> bool;

	private:
		auto bake( ) -> void;

		std::array< std::vector< float >, 12 > pieces { };
		std::array< std::vector< float >, 12 > scored { };
		std::array< std::array< float, 4 >, 12 > shapes { };
		float empty_variance = 0.f;
		float piece_variance = 0.f;
		bool loaded			 = false;
	};
}
