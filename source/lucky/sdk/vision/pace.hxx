#pragma once

#include <array>
#include <chrono>
#include <cstdint>

namespace lucky
{
	inline auto next_sample( const std::chrono::steady_clock::time_point now, const std::chrono::steady_clock::time_point scheduled, const std::chrono::milliseconds period ) -> std::chrono::steady_clock::time_point
	{
		if ( period.count( ) <= 0 )
			return now;

		if ( now < scheduled )
			return scheduled;

		const auto late	 = std::chrono::duration_cast< std::chrono::milliseconds >( now - scheduled );
		const auto steps = late.count( ) / period.count( ) + 1;
		return scheduled + period * static_cast< int >( steps );
	}

	struct stability_t
	{
		std::array< char, 64 > previous { };
		bool have	= false;
		int repeats = 0;
	};

	inline auto note_observation( stability_t& state, const bool readable, const std::array< char, 64 >* squares ) -> int
	{
		if ( !readable || squares == nullptr )
		{
			state.have	  = false;
			state.repeats = 0;
			return 0;
		}

		if ( state.have && state.previous == *squares )
			++state.repeats;
		else
			state.repeats = 1;

		state.previous = *squares;
		state.have	   = true;
		return state.repeats;
	}

	struct board_hold_t
	{
		bool held  = false;
		int x	   = 0;
		int y	   = 0;
		int width  = 0;
		int height = 0;
	};

	inline auto keep_board( const board_hold_t& hold, const bool moved, const bool lost, const bool asked ) -> bool
	{
		return hold.held && hold.width >= 64 && hold.height >= 64 && !moved && !lost && !asked;
	}

	struct span_t
	{
		long long values[ 64 ] { };
		int count  = 0;
		int cursor = 0;

		auto add( const long long sample ) -> void
		{
			values[ cursor ] = sample;
			cursor			 = ( cursor + 1 ) % 64;

			if ( count < 64 )
				++count;
		}

		auto average( ) const -> long long
		{
			if ( count <= 0 )
				return 0;

			auto sum = 0ll;

			for ( auto index = 0; index < count; ++index )
				sum += values[ index ];

			return sum / count;
		}

		auto p95( ) const -> long long
		{
			if ( count <= 0 )
				return 0;

			long long ordered[ 64 ] { };

			for ( auto index = 0; index < count; ++index )
				ordered[ index ] = values[ index ];

			for ( auto left = 0; left < count; ++left )
			{
				for ( auto right = left + 1; right < count; ++right )
				{
					if ( ordered[ right ] >= ordered[ left ] )
						continue;

					const auto swap	 = ordered[ left ];
					ordered[ left ]	 = ordered[ right ];
					ordered[ right ] = swap;
				}
			}

			auto index = ( count * 95 ) / 100;

			if ( index >= count )
				index = count - 1;

			return ordered[ index ];
		}
	};
}
