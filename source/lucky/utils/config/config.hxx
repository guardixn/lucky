#pragma once

#include <utils/singleton/singleton.hxx>

#include <array>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace lucky
{
	inline constexpr std::string_view default_net = "nn-1a298aa575a0.nnue";
	inline constexpr int max_lines				= 16;

	struct engine_profile_t
	{
		std::string name;
		int elo	   = 3190;
		bool uncapped = true;
		std::string net;
	};

	struct settings_t
	{
		int elo			   = 2200;
		bool uncapped	   = true;
		int movetime_ms	   = 200;
		int depth_limit	   = 0;
		int node_limit	   = 0;
		int move_overhead  = 10;
		int arrow_opacity  = 100;
		bool keep_thinking = true;
		int humanization   = 0;
		int threads		   = 4;
		int hash_mb		   = 128;
		int lines		   = 4;
		bool all_lines	   = false;

		float confidence	 = 0.08f;
		bool white_at_bottom = true;
		bool resync_white	 = true;
		bool auto_resync	 = true;
		bool auto_orient	 = false;

		bool always_on_top = false;
		bool final_only	   = false;
		bool show_reply	   = true;

		int board_x	   = 0;
		int board_y	   = 0;
		int board_w	   = 0;
		int board_h	   = 0;
		bool has_board = false;

		std::string window_process;
		std::string stockfish;
		std::string net;
		std::string lc0_net;
		std::string engine = "stockfish";
		std::vector< engine_profile_t > profiles;

		std::array< int, 4 > color_green { 78, 214, 96, 245 };
		std::array< int, 4 > color_yellow { 232, 198, 64, 230 };
		std::array< int, 4 > color_orange { 232, 142, 52, 210 };
		std::array< int, 4 > color_blue { 64, 176, 232, 200 };
	};

	class config_t : public singleton_t< config_t >
	{
	public:
		auto install( ) -> void;
		auto load( ) -> void;
		auto save( ) const -> void;

		auto get( ) const -> settings_t;
		auto update( settings_t& next ) -> void;

		auto directory( ) const -> std::filesystem::path;

	private:
		std::filesystem::path root;
		settings_t settings { };

		mutable std::mutex gate;
	};

	auto store_profile( settings_t& settings ) -> void;
	auto load_profile( settings_t& settings ) -> bool;
	auto select_engine( settings_t& settings, std::string name ) -> void;
	auto sync_lc0_rating( settings_t& settings ) -> void;
}
