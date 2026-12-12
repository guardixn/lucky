#pragma once

#include <utils/config/config.hxx>
#include <utils/singleton/singleton.hxx>

#include <Windows.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace lucky
{
	struct ranked_move_t
	{
		int rank  = 0;
		int depth = 0;

		std::string san;
		std::string uci;
		std::string reply;
		std::string answer;
		std::string line;

		int score_cp  = 0;
		int mate	  = 0;
		bool has_mate = false;
	};

	inline auto player_uci( const ranked_move_t& move, const bool your_turn ) -> std::string_view
	{
		if ( your_turn )
			return move.uci;

		return move.reply;
	}

	struct analysis_t
	{
		std::string fen;
		std::vector< ranked_move_t > moves;

		int line_count = 0;
		int depth	   = 0;

		std::uint64_t nps	 = 0;
		std::uint64_t search = 0;

		bool running	   = false;
		bool searching	   = false;
		bool white_to_move = true;

		std::string status;
	};

	inline auto engine_retry( const std::string_view status ) -> bool
	{
		return status == "engine stopped" || status == "engine failed to start" || status == "failed to start engine" || status == "engine not found" || status == "recovering";
	}

	class engine_t : public singleton_t< engine_t >
	{
	public:
		~engine_t( );

		auto start( ) -> bool;
		auto stop( ) -> void;
		auto set_options( ) -> void;
		auto submit( std::string fen, int legal_moves, bool force = false ) -> void;
		auto recover( ) -> bool;
		auto snapshot( ) const -> analysis_t;

	private:
		struct command_t
		{
			enum class kind
			{
				options,
				go,
				halt,
				quit
			};

			kind type = kind::quit;
			settings_t options { };
			std::string fen;
			int multipv = 1;
		};

		auto write_line( std::string_view text ) -> bool;
		auto read_some( ) -> bool;
		auto pop_line( std::string& out ) -> bool;
		auto wait_for( std::string_view token, std::uint32_t timeout_ms ) -> bool;
		auto send_options( const settings_t& opt, int lines ) -> void;
		auto begin_search( ) -> void;
		auto on_line( const std::string& line ) -> void;
		auto pump( ) -> void;
		auto reader_main( ) -> void;
		auto finish_handshake( bool ok, std::string status ) -> void;
		auto close_process( ) -> void;

		mutable std::mutex gate;
		std::mutex write_gate;
		std::condition_variable ready;
		std::thread reader;
		std::atomic< bool > alive { false };
		bool handshake_done = false;
		bool handshake_ok	= false;

		HANDLE process		  = nullptr;
		HANDLE process_thread = nullptr;
		HANDLE stdin_write	  = nullptr;
		HANDLE stdout_read	  = nullptr;

		std::string carry;
		settings_t options { };

		bool options_dirty = true;
		bool searching	   = false;
		bool stop_sent	   = false;
		bool waiting_ready = false;

		std::string desired_fen;
		std::string active_fen;
		std::string done_fen;
		int desired_multipv = 8;
		int applied_multipv = 0;
		int done_lines		= 0;
		bool done_valid		= false;
		bool hold_search	= false;
		int deaths			= 0;
		int backoff_ms		= 200;
		std::chrono::steady_clock::time_point next_retry { };

		std::string applied_net;

		std::uint64_t search = 0;
		analysis_t analysis { };
		std::deque< command_t > queue;
	};
}
