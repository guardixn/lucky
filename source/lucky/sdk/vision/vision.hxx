#pragma once

#include <utils/singleton/singleton.hxx>

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace lucky
{
	struct frame_t
	{
		std::vector< std::uint8_t > bgra;
		int width			= 0;
		int height			= 0;
		std::uint64_t frame = 0;

		std::array< char, 64 > squares { };
		std::array< float, 64 > gaps { };
		float confidence	 = 0.f;
		bool stable			 = false;
		bool recognized		 = false;
		bool templates_ready = false;

		bool synced			 = false;
		bool white_to_move	 = true;
		bool white_at_bottom = true;

		std::string fen;
		std::string note;
		std::string suggest;
		std::vector< std::string > played;
	};

	class vision_t : public singleton_t< vision_t >
	{
	public:
		auto start( ) -> void;
		auto stop( ) -> void;
		auto request_learn( ) -> void;
		auto request_resync( ) -> void;
		auto request_suggest( ) -> void;
		auto set_paused( bool next ) -> void;
		auto watch( void* window ) -> void;
		auto watched( ) const -> void*;
		auto frame( ) const -> frame_t;

	private:
		auto loop( ) -> void;

		mutable std::mutex gate;
		std::atomic< bool > running { false };
		std::atomic< bool > paused { false };
		std::atomic< void* > browser { nullptr };
		bool learn	 = false;
		bool resync	 = false;
		bool suggest = false;
		std::string suggestion;
		frame_t published { };
		std::thread worker;
	};
}
