#pragma once

#include <utils/singleton/singleton.hxx>

#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>

namespace lucky
{
	inline constexpr std::string_view default_net = "nn-1a298aa575a0.nnue";

	struct settings_t
	{
		int elo			   = 2200;
		bool uncapped	   = true;
		int movetime_ms	   = 200;
		int depth_limit	   = 0;
		int move_overhead  = 10;
		bool keep_thinking = true;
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
	};

	class config_t : public singleton_t< config_t >
	{
	public:
		auto install( ) -> void;
		auto load( ) -> void;
		auto save( ) const -> void;

		auto get( ) const -> settings_t;
		auto update( const settings_t& next ) -> void;

		auto directory( ) const -> std::filesystem::path;

	private:
		std::filesystem::path root;
		settings_t settings { };

		mutable std::mutex gate;
	};
}
