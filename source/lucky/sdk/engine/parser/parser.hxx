#pragma once

#include <sdk/engine/engine.hxx>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lucky
{
	struct parsed_line_t
	{
		bool info	  = false;
		bool bestmove = false;
		bool uciok	  = false;
		bool readyok  = false;
		bool bounded  = false;

		std::string best;
		std::string ponder;

		int multipv = 1;
		int depth	= 0;

		bool has_score = false;

		int score_cp = 0;

		bool has_mate = false;
		int mate	  = 0;

		std::uint64_t nps = 0;
		std::vector< std::string > pv;
	};

	auto parse_line( std::string_view line ) -> parsed_line_t;
	auto to_ranked( std::string_view fen, const parsed_line_t& line ) -> std::optional< ranked_move_t >;
}
