#pragma once

#include <utils/singleton/singleton.hxx>

#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace lucky
{
	enum class sync_state : std::uint8_t
	{
		none,
		synced,
		unsynced
	};

	class tracker_t : public singleton_t< tracker_t >
	{
	public:
		auto at_start( const std::array< char, 64 >& squares ) const -> bool;
		auto reset_start( ) -> void;

		auto resync( const std::array< char, 64 >& squares, bool white_to_move ) -> bool;
		auto adopt( const std::array< char, 64 >& squares, bool prefer_white ) -> bool;
		auto playable( const std::array< char, 64 >& squares ) const -> bool;

		auto turn_ok( const std::array< char, 64 >& squares, bool white_to_move ) const -> bool;
		auto grid_ok( const std::array< char, 64 >& squares ) const -> bool;

		auto observe( const std::array< char, 64 >& squares ) -> bool;

		auto white_to_move( ) const -> bool;

		auto legal_count( ) const -> int;

		std::string fen;
		std::string note = "not synced";
		std::vector< std::string > played;

		std::array< char, 64 > current { };

		sync_state sync = sync_state::none;

	private:
		struct remembered_t
		{
			std::string fen;
			std::array< char, 64 > squares { };
		};

		auto remember( ) -> void;

		auto restore( const std::array< char, 64 >& squares ) -> bool;
		auto in_past( const std::array< char, 64 >& squares ) const -> bool;

		auto cooling( ) const -> bool;

		auto follow( const std::array< char, 64 >& squares ) -> bool;

		std::array< remembered_t, 8 > past { };
		int past_count = 0;

		std::array< char, 64 > held { };
		bool held_set	 = false;
		int held_repeats = 0;
		int held_changed = 0;

		std::array< char, 64 > skip { };
		bool have_skip = false;

		std::chrono::steady_clock::time_point moved_at { };
	};
}
