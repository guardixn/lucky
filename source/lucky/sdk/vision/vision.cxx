#include "vision.hxx"

#include <sdk/vision/templates/templates.hxx>
#include <sdk/vision/board/board.hxx>
#include <sdk/vision/classifier/classifier.hxx>
#include <sdk/vision/pace.hxx>
#include <sdk/vision/suggest/suggest.hxx>

#include <sdk/vision/capture/capture.hxx>
#include <sdk/engine/engine.hxx>
#include <sdk/engine/tracker/tracker.hxx>
#include <utils/config/config.hxx>
#include <spdlog/spdlog.h>

#include <Windows.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <format>

static auto bottom_side( const std::array< char, 64 >& screen ) -> int
{
	auto white = 0;
	auto black = 0;

	for ( auto row = 6; row < 8; ++row )
	{
		for ( auto column = 0; column < 8; ++column )
		{
			const auto piece = screen[ static_cast< std::size_t >( row * 8 + column ) ];

			if ( piece >= 'A' && piece <= 'Z' )
				++white;
			else if ( piece >= 'a' && piece <= 'z' )
				++black;
		}
	}

	if ( white >= black + 2 )
		return 1;

	if ( black >= white + 2 )
		return -1;

	return 0;
}

static auto half_side( const std::array< char, 64 >& screen ) -> int
{
	auto score = 0;

	for ( auto row = 0; row < 8; ++row )
	{
		for ( auto column = 0; column < 8; ++column )
		{
			const auto piece  = screen[ static_cast< std::size_t >( row * 8 + column ) ];
			const auto bottom = row >= 4;

			if ( piece >= 'A' && piece <= 'Z' )
				score += bottom ? 1 : -1;
			else if ( piece >= 'a' && piece <= 'z' )
				score += bottom ? -1 : 1;
		}
	}

	if ( score >= 2 )
		return 1;

	if ( score <= -2 )
		return -1;

	return 0;
}

static auto tint_of( const std::uint8_t* bgra, const int width, const int height, const int column, const int row ) -> float
{
	const auto box = lucky::square_at( column, row, width, height );

	if ( box.width < 8 || box.height < 8 )
		return 0.f;

	const auto margin = std::max( 1, box.width / 8 );
	const auto step	  = std::max( 1, box.width / 16 );
	auto sum		  = 0.0;
	auto count		  = 0;

	for ( auto y = box.y; y < box.y + box.height; y += step )
	{
		const auto* pixels = bgra + static_cast< std::size_t >( y ) * static_cast< std::size_t >( width ) * 4;

		for ( auto x = box.x; x < box.x + box.width; x += step )
		{
			const auto edge = x < box.x + margin || y < box.y + margin || x >= box.x + box.width - margin || y >= box.y + box.height - margin;

			if ( !edge )
				continue;

			const auto* pixel = pixels + static_cast< std::size_t >( x ) * 4;
			sum += ( static_cast< double >( pixel[ 1 ] ) + static_cast< double >( pixel[ 2 ] ) ) * 0.5 - static_cast< double >( pixel[ 0 ] );
			++count;
		}
	}

	if ( count == 0 )
		return 0.f;

	return static_cast< float >( sum / static_cast< double >( count ) );
}

static auto highlight_turn( const std::uint8_t* bgra, const int width, const int height, const std::array< char, 64 >& squares, const bool white_at_bottom, bool& white_to_move ) -> bool
{
	float score[ 64 ] { };
	float best_score[ 3 ] { -100000.f, -100000.f, -100000.f };
	int best_index[ 3 ] { 0, 0, 0 };

	for ( auto index = 0; index < 64; ++index )
	{
		const auto tint = tint_of( bgra, width, height, index % 8, index / 8 );
		score[ index ]	= tint;

		if ( tint > best_score[ 0 ] )
		{
			best_score[ 2 ] = best_score[ 1 ];
			best_index[ 2 ] = best_index[ 1 ];
			best_score[ 1 ] = best_score[ 0 ];
			best_index[ 1 ] = best_index[ 0 ];
			best_score[ 0 ] = tint;
			best_index[ 0 ] = index;
		}
		else if ( tint > best_score[ 1 ] )
		{
			best_score[ 2 ] = best_score[ 1 ];
			best_index[ 2 ] = best_index[ 1 ];
			best_score[ 1 ] = tint;
			best_index[ 1 ] = index;
		}
		else if ( tint > best_score[ 2 ] )
		{
			best_score[ 2 ] = tint;
			best_index[ 2 ] = index;
		}
	}

	float ordered[ 64 ] { };
	std::copy( score, score + 64, ordered );
	std::nth_element( ordered, ordered + 32, ordered + 64 );

	if ( best_score[ 0 ] - ordered[ 32 ] < 8.f || best_score[ 1 ] - ordered[ 32 ] < 6.f )
		return false;

	if ( best_score[ 0 ] - best_score[ 2 ] < 4.f || best_score[ 1 ] - best_score[ 2 ] < 3.f )
		return false;

	const auto first	   = lucky::board_index( best_index[ 0 ] / 8, best_index[ 0 ] % 8, white_at_bottom );
	const auto second	   = lucky::board_index( best_index[ 1 ] / 8, best_index[ 1 ] % 8, white_at_bottom );
	const auto left		   = squares[ static_cast< std::size_t >( first ) ];
	const auto right	   = squares[ static_cast< std::size_t >( second ) ];
	const auto left_piece  = left != '.' && left != '\0';
	const auto right_piece = right != '.' && right != '\0';

	if ( left_piece == right_piece )
		return false;

	const auto piece = left_piece ? left : right;
	const auto white = piece >= 'A' && piece <= 'Z';

	if ( !white && ( piece < 'a' || piece > 'z' ) )
		return false;

	white_to_move = !white;
	return true;
}

static auto choose_side( const std::uint8_t* bgra, const int width, const int height, const std::array< char, 64 >& squares, const bool white_at_bottom, const bool manual, const bool manual_white, bool& side ) -> bool
{
	auto& tracker = lucky::tracker_t::instance( );

	if ( tracker.at_start( squares ) )
	{
		side = true;
		return true;
	}

	if ( highlight_turn( bgra, width, height, squares, white_at_bottom, side ) && tracker.turn_ok( squares, side ) )
		return true;

	const auto white_ok = tracker.turn_ok( squares, true );
	const auto black_ok = tracker.turn_ok( squares, false );

	if ( white_ok != black_ok )
	{
		side = white_ok;
		return true;
	}

	if ( !manual )
		return false;

	side = manual_white;

	if ( tracker.turn_ok( squares, side ) )
		return true;

	side = !side;
	return tracker.turn_ok( squares, side );
}

static auto submit_ours( lucky::engine_t& engine, lucky::tracker_t& tracker, const bool mine, bool& told ) -> void
{
	if ( tracker.white_to_move( ) != mine )
	{
		if ( !told )
		{
			spdlog::info( "opponent to move" );
			told = true;
		}
	}
	else
		told = false;

	engine.submit( tracker.fen, tracker.legal_count( ) );
}

static auto place_board( const lucky::screen_t& screen, const bool white_at_bottom ) -> lucky::result_t
{
	lucky::result_t result;
	result.ok		  = screen.ok;
	result.confidence = screen.confidence;

	if ( !screen.ok )
		return result;

	for ( auto row = 0; row < 8; ++row )
	{
		for ( auto column = 0; column < 8; ++column )
		{
			const auto from			= row * 8 + column;
			const auto index		= lucky::board_index( row, column, white_at_bottom );
			result.squares[ index ] = screen.pieces[ static_cast< std::size_t >( from ) ];
			result.gaps[ index ]	= screen.gaps[ static_cast< std::size_t >( from ) ];
		}
	}

	return result;
}

static auto settled_squares( std::array< std::array< char, 3 >, 64 >& votes, std::array< int, 64 >& counts, const int slot, const lucky::result_t& raw, const std::array< char, 64 >& shown, const bool ready ) -> std::array< char, 64 >
{
	std::array< char, 64 > next = shown;

	for ( auto index = 0; index < 64; ++index )
	{
		auto seen = raw.squares[ static_cast< std::size_t >( index ) ];

		if ( ready && raw.gaps[ static_cast< std::size_t >( index ) ] < 0.05f && seen != shown[ static_cast< std::size_t >( index ) ] )
			seen = shown[ static_cast< std::size_t >( index ) ];

		votes[ static_cast< std::size_t >( index ) ][ static_cast< std::size_t >( slot ) ] = seen;

		if ( counts[ static_cast< std::size_t >( index ) ] < 3 )
			++counts[ static_cast< std::size_t >( index ) ];

		const auto samples = counts[ static_cast< std::size_t >( index ) ];
		auto choice		   = seen;
		auto best_hits	   = 0;

		for ( auto sample = 0; sample < samples; ++sample )
		{
			const auto piece = votes[ static_cast< std::size_t >( index ) ][ static_cast< std::size_t >( sample ) ];
			auto hits		 = 0;

			for ( auto other = 0; other < samples; ++other )
			{
				if ( votes[ static_cast< std::size_t >( index ) ][ static_cast< std::size_t >( other ) ] == piece )
					++hits;
			}

			if ( hits > best_hits )
			{
				best_hits = hits;
				choice	  = piece;
			}
		}

		const auto sure = raw.gaps[ static_cast< std::size_t >( index ) ] >= 0.7f;

		if ( !ready || best_hits >= 2 || sure )
			next[ static_cast< std::size_t >( index ) ] = sure ? seen : choice;
	}

	return next;
}

auto lucky::vision_t::start( ) -> void
{
	if ( worker.joinable( ) )
		return;

	running.store( true );
	worker = std::thread( [ this ]( ) { loop( ); } );
}

auto lucky::vision_t::stop( ) -> void
{
	running.store( false );

	if ( worker.joinable( ) )
		worker.join( );
}

auto lucky::vision_t::request_learn( ) -> void
{
	const std::lock_guard lock( gate );
	learn = true;
}

auto lucky::vision_t::request_resync( ) -> void
{
	const std::lock_guard lock( gate );
	resync = true;
}

auto lucky::vision_t::request_suggest( ) -> void
{
	const std::lock_guard lock( gate );
	suggest = true;
}

auto lucky::vision_t::set_paused( const bool next ) -> void
{
	paused.store( next );
}

auto lucky::vision_t::watch( void* window ) -> void
{
	browser.store( window );
}

auto lucky::vision_t::watched( ) const -> void*
{
	return browser.load( );
}

auto lucky::vision_t::frame( ) const -> frame_t
{
	const std::lock_guard lock( gate );
	frame_t copy;
	copy.width			 = published.width;
	copy.height			 = published.height;
	copy.frame			 = published.frame;
	copy.squares		 = published.squares;
	copy.gaps			 = published.gaps;
	copy.confidence		 = published.confidence;
	copy.stable			 = published.stable;
	copy.recognized		 = published.recognized;
	copy.templates_ready = published.templates_ready;
	copy.synced			 = published.synced;
	copy.white_to_move	 = published.white_to_move;
	copy.white_at_bottom = published.white_at_bottom;
	copy.fen			 = published.fen;
	copy.note			 = published.note;
	copy.suggest		 = published.suggest;
	copy.played			 = published.played;
	return copy;
}

auto lucky::vision_t::loop( ) -> void
{
	const auto root = config_t::instance( ).directory( );

	auto& templates = templates_t::instance( );
	if ( templates.load( root ) )
		spdlog::info( "loaded piece set from {}", root.string( ) );

	auto& net = net_t::instance( );
	if ( !net.load( root / "piece_classifier.onnx" ) )
		spdlog::info( "piece net missing, using templates" );

	auto& tracker = tracker_t::instance( );
	auto& engine  = engine_t::instance( );

	std::array< char, 64 > previous { };
	std::array< char, 64 > settled { };
	std::array< float, 64 > seen_gaps { };

	std::array< std::array< char, 3 >, 64 > votes { };
	std::array< int, 64 > vote_counts { };

	auto vote_slot	 = 0;
	auto votes_ready = false;

	auto have_orient   = false;
	auto settled_white = true;

	stability_t steady_read { };
	board_hold_t held_box { };

	std::vector< std::uint8_t > scratch;
	std::vector< std::uint8_t > prior;
	std::vector< std::uint8_t > baseline;

	std::array< bool, 64 > last_motion { };

	auto have_motion   = false;
	auto have_baseline = false;
	auto need_full	   = true;
	auto have_screen   = false;

	screen_t held_screen { };

	auto last_confidence = 0.f;

	auto timing_tick = 0;
	auto last_dirty	 = 0;

	span_t bind_span { };
	span_t capture_span { };
	span_t copy_span { };
	span_t diff_span { };
	span_t infer_span { };
	span_t template_span { };
	span_t settle_span { };
	span_t tracker_span { };
	span_t loop_span { };

	auto told_opponent = false;

	auto next = std::chrono::steady_clock::now( );

	while ( running.load( ) )
	{
		const auto loop_started = std::chrono::steady_clock::now( );
		const auto config		= config_t::instance( ).get( );

		if ( paused.load( ) )
		{
			{
				const std::lock_guard lock( gate );
				published.note = "placing the board frame";
			}

			std::this_thread::sleep_until( next );
			next = next_sample( std::chrono::steady_clock::now( ), next, std::chrono::milliseconds( 50 ) );
			continue;
		}

		auto learn_now	 = false;
		auto resync_now	 = false;
		auto suggest_now = false;

		{
			const std::lock_guard lock( gate );

			learn_now	= learn;
			resync_now	= resync;
			suggest_now = suggest;
			learn		= false;
			resync		= false;
			suggest		= false;
		}

		frame_t local;
		local.templates_ready = templates.ready( ) || net.ready( );
		local.note			  = tracker.note;
		local.fen			  = tracker.fen;
		local.synced		  = tracker.sync == sync_state::synced;
		local.white_to_move	  = tracker.white_to_move( );

		window_t bound { };

		if ( config.has_board && !config.window_process.empty( ) )
		{
			const auto bind_started = std::chrono::steady_clock::now( );
			bound					= window_bind( browser.load( ), config.window_process );
			bind_span.add( std::chrono::duration_cast< std::chrono::microseconds >( std::chrono::steady_clock::now( ) - bind_started ).count( ) );

			if ( bound.handle == nullptr )
				bound = window_find( config.window_process );
			if ( bound.handle != nullptr )
				browser.store( bound.handle );
		}

		shot_t shot { };

		if ( bound.handle != nullptr )
		{
			const auto capture_started = std::chrono::steady_clock::now( );

			shot = capture_window( bound.handle, config.board_x, config.board_y, config.board_w, config.board_h );
			capture_span.add( std::chrono::duration_cast< std::chrono::microseconds >( std::chrono::steady_clock::now( ) - capture_started ).count( ) );
		}

		if ( !config.has_board || config.board_w < 64 || config.board_h < 64 || config.window_process.empty( ) )
			local.note = "press Home to place the board on the browser";
		else if ( bound.handle == nullptr )
			local.note = "browser is not open";
		else if ( shot.ok )
		{
			static auto logged = false;
			if ( !logged )
			{
				logged = true;
				spdlog::info( "reading {} {}x{}", bound.process, shot.width, shot.height );
			}

			const auto bytes = static_cast< std::size_t >( shot.width ) * static_cast< std::size_t >( shot.height ) * 4;
			if ( scratch.size( ) != bytes )
				scratch.resize( bytes );

			const auto copy_started = std::chrono::steady_clock::now( );
			std::memcpy( scratch.data( ), shot.bgra, bytes );
			copy_span.add( std::chrono::duration_cast< std::chrono::microseconds >( std::chrono::steady_clock::now( ) - copy_started ).count( ) );
			local.width	 = shot.width;
			local.height = shot.height;
			local.frame	 = 1;

			if ( suggest_now && shot.window != nullptr && !keep_board( held_box, false, false, true ) )
			{
				const auto found = suggest_board( shot.window, shot.window_w, shot.window_h );

				if ( found.ok )
				{
					held_box.held		= true;
					held_box.x			= found.x;
					held_box.y			= found.y;
					held_box.width		= found.width;
					held_box.height		= found.height;
					const auto origin_x = found.x - shot.inset_x;
					const auto origin_y = found.y - shot.inset_y;
					suggestion			= std::format( "Suggested {},{}  {}x{}. Home places the frame.", origin_x, origin_y, found.width, found.height );
					spdlog::info( "{}", suggestion );
				}
				else
					suggestion = "No board found in this window.";
			}

			auto absorb_now = false;

			if ( learn_now )
			{
				auto side = config.white_at_bottom;
				std::string error;

				if ( templates.learn_opening( scratch.data( ), local.width, local.height, side, error ) && templates.save( root ) )
				{
					tracker.reset_start( );
					submit_ours( engine, tracker, side, told_opponent );

					local.white_at_bottom = side;
					local.note			  = side ? "learned the piece set, you are white" : "learned the piece set, you are black";

					have_orient	  = true;
					settled_white = side;

					spdlog::info( "learned piece set" );
				}
				else if ( templates.ready( ) )
					absorb_now = true;
				else
				{
					local.note = error.empty( ) ? "could not learn this position" : error;
					spdlog::error( "{}", local.note );
				}

				local.templates_ready = templates.ready( ) || net.ready( );
			}

			const auto diff_started = std::chrono::steady_clock::now( );

			std::array< bool, 64 > motion { };
			auto agree = false;

			if ( prior.size( ) == scratch.size( ) )
			{
				changed_squares( prior.data( ), scratch.data( ), local.width, local.height, motion );

				if ( have_motion && motion == last_motion )
					agree = true;

				last_motion = motion;
				have_motion = true;
			}
			else
				have_motion = false;

			if ( prior.size( ) != scratch.size( ) )
				prior.resize( scratch.size( ) );

			std::memcpy( prior.data( ), scratch.data( ), scratch.size( ) );

			if ( learn_now )
				agree = true;

			diff_span.add( std::chrono::duration_cast< std::chrono::microseconds >( std::chrono::steady_clock::now( ) - diff_started ).count( ) );
			std::array< bool, 64 > dirty { };

			auto dirty_count = 0;
			auto full		 = false;

			if ( agree )
			{
				if ( learn_now || need_full || !have_baseline || baseline.size( ) != scratch.size( ) )
				{
					dirty.fill( true );
					dirty_count = 64;
					full		= true;
				}
				else
				{
					dirty_count = changed_squares( baseline.data( ), scratch.data( ), local.width, local.height, dirty );
					full		= dirty_count == 64;
				}
			}

			last_dirty				 = dirty_count;
			auto screen				 = held_screen;
			auto fresh				 = false;
			auto weak				 = false;
			auto used_net			 = false;
			const auto infer_started = std::chrono::steady_clock::now( );

			if ( agree && dirty_count > 0 )
			{
				if ( net.ready( ) )
				{
					if ( !have_screen )
						screen.pieces.fill( '.' );

					used_net = net.classify( scratch.data( ), local.width, local.height, dirty, screen );

					if ( used_net )
					{
						for ( auto index = 0; index < 64; ++index )
						{
							if ( dirty[ static_cast< std::size_t >( index ) ] && screen.gaps[ static_cast< std::size_t >( index ) ] < 0.55f )
								weak = true;
						}
					}
				}

				if ( !used_net )
				{
					const auto template_started = std::chrono::steady_clock::now( );
					screen						= templates.classify( scratch.data( ), local.width, local.height );
					template_span.add( std::chrono::duration_cast< std::chrono::microseconds >( std::chrono::steady_clock::now( ) - template_started ).count( ) );
					full = screen.ok;
				}

				fresh = screen.ok;

				if ( fresh && weak && !full )
				{
					fresh	  = false;
					need_full = true;
				}
			}

			infer_span.add( std::chrono::duration_cast< std::chrono::microseconds >( std::chrono::steady_clock::now( ) - infer_started ).count( ) );
			const auto settle_started = std::chrono::steady_clock::now( );
			auto orient				  = have_orient ? settled_white : config.white_at_bottom;

			if ( fresh )
			{
				auto bottom = bottom_side( screen.pieces );
				if ( !bottom )
					bottom = half_side( screen.pieces );

				if ( bottom != 0 )
				{
					const auto wanted	 = bottom > 0;
					const auto wanted_ok = tracker.playable( place_board( screen, wanted ).squares );
					const auto other_ok	 = tracker.playable( place_board( screen, !wanted ).squares );

					if ( wanted_ok || !other_ok )
						orient = wanted;
				}
				else
				{
					const auto white_ok = tracker.playable( place_board( screen, true ).squares );
					const auto black_ok = tracker.playable( place_board( screen, false ).squares );

					if ( white_ok != black_ok )
						orient = white_ok;
				}

				if ( !have_orient || orient != settled_white )
				{
					votes_ready = false;
					vote_slot	= 0;

					vote_counts.fill( 0 );
					settled.fill( '\0' );

					have_orient	  = true;
					settled_white = orient;
				}
			}

			result_t matched { };

			if ( fresh )
			{
				matched = place_board( screen, orient );

				if ( !tracker.grid_ok( matched.squares ) )
				{
					fresh	   = false;
					need_full  = true;
					matched.ok = false;
				}
			}

			const auto dragging = ( GetAsyncKeyState( VK_LBUTTON ) & 0x8000 ) != 0;
			if ( dragging )
				fresh = false;

			if ( fresh )
			{
				held_screen		= screen;
				have_screen		= true;
				last_confidence = screen.confidence;
				need_full		= used_net && ( weak || screen.confidence < 0.55f );
			}

			local.white_at_bottom = orient;

			if ( absorb_now && fresh && matched.ok && templates.absorb( scratch.data( ), local.width, local.height, matched.squares, orient ) && templates.save( root ) )
			{
				local.note = orient ? "learned this position, you are white" : "learned this position, you are black";
				spdlog::info( "learned mid-game position" );

				auto side = true;

				if ( tracker.sync != sync_state::synced && choose_side( scratch.data( ), local.width, local.height, matched.squares, orient, false, false, side ) && tracker.adopt( matched.squares, side ) )
					submit_ours( engine, tracker, orient, told_opponent );
			}
			else if ( absorb_now )
				local.note = "could not learn this position";

			const auto steady = agree && have_screen && dirty_count == 0;
			auto track		  = false;

			if ( dragging )
			{
				matched.ok		= false;
				matched.squares = tracker.sync == sync_state::synced ? tracker.current : settled;

				local.squares	 = matched.squares;
				local.recognized = tracker.sync == sync_state::synced || have_screen;
				local.confidence = last_confidence;
				local.stable	 = false;

				if ( resync_now )
				{
					const std::lock_guard lock( gate );
					resync = true;
				}
			}
			else if ( fresh && matched.ok )
				track = true;
			else if ( steady )
			{
				matched.ok		   = true;
				matched.squares	   = settled;
				matched.confidence = last_confidence;

				track = true;
			}
			else
			{
				local.squares	 = settled;
				local.recognized = have_screen;
				local.confidence = last_confidence;
				local.stable	 = false;
			}

			if ( track && matched.ok )
			{
				if ( fresh )
				{
					const auto raw = matched.squares;
					settled		   = settled_squares( votes, vote_counts, vote_slot, matched, settled, votes_ready );

					vote_slot	= ( vote_slot + 1 ) % 3;
					votes_ready = true;

					matched.squares = settled;

					if ( settled == raw )
					{
						if ( baseline.size( ) != scratch.size( ) )
							baseline.resize( scratch.size( ) );

						std::memcpy( baseline.data( ), scratch.data( ), scratch.size( ) );
						have_baseline = true;
					}
					else
						need_full = true;
				}

				local.squares	 = matched.squares;
				local.recognized = true;

				if ( fresh )
					seen_gaps = matched.gaps;
				local.confidence = matched.confidence;
			}

			settle_span.add( std::chrono::duration_cast< std::chrono::microseconds >( std::chrono::steady_clock::now( ) - settle_started ).count( ) );

			const auto readable = !dragging && track && matched.ok;
			const auto repeats	= note_observation( steady_read, readable, readable ? &matched.squares : nullptr );
			const auto clear	= readable && matched.confidence >= config.confidence;
			local.stable		= clear && repeats >= 2;

			const auto synced = tracker.sync == sync_state::synced;
			if ( !dragging && local.stable && !synced && tracker.at_start( matched.squares ) )
			{
				tracker.reset_start( );
				submit_ours( engine, tracker, local.white_at_bottom, told_opponent );
				local.note = tracker.note;
			}
			else if ( !dragging && ( resync_now || ( config.auto_resync && local.stable && steady_read.repeats >= 3 && !synced ) ) )
			{
				auto side = true;

				local.note = "resynchronising";

				auto placed = false;

				if ( !matched.ok )
					local.note = templates.ready( ) || net.ready( ) ? "reading the position" : "learn a piece set before resync";
				else if ( choose_side( scratch.data( ), local.width, local.height, matched.squares, local.white_at_bottom, resync_now, config.resync_white, side ) && tracker.adopt( matched.squares, side ) )
					placed = true;
				else if ( !tracker.fen.empty( ) && tracker.note == "resynchronising" && tracker.adopt( matched.squares, tracker.white_to_move( ) ) )
					placed = true;

				if ( placed )
				{
					submit_ours( engine, tracker, local.white_at_bottom, told_opponent );
					local.note = tracker.note;

					if ( !resync_now )
						spdlog::info( "auto resync {}", tracker.fen );
				}
				else if ( matched.ok )
					local.note = resync_now ? "could not read a legal side" : "reading the position";
			}
			else if ( !dragging && steady_read.repeats >= 2 && synced )
			{
				const auto tracker_started = std::chrono::steady_clock::now( );
				const auto followed		   = tracker.observe( matched.squares );
				tracker_span.add( std::chrono::duration_cast< std::chrono::microseconds >( std::chrono::steady_clock::now( ) - tracker_started ).count( ) );
				if ( followed )
					submit_ours( engine, tracker, local.white_at_bottom, told_opponent );

				local.note = tracker.note;

				if ( !followed && matched.squares != tracker.current )
					local.note = "holding the last position";
			}
			else if ( local.stable && !synced )
				local.note = config.auto_resync ? "reading the position" : "press Resync to read this position";

			local.templates_ready = templates.ready( ) || net.ready( );
			local.fen			  = tracker.fen;
			local.synced		  = tracker.sync == sync_state::synced;
			local.white_to_move	  = tracker.white_to_move( );

			if ( local.note.empty( ) )
				local.note = tracker.note;

			if ( local.synced && ( local.note == "synced" || local.note == "resynced" || local.note == "start position" ) )
			{
				local.note = local.white_at_bottom ? "you are white" : "you are black";
				local.note += tracker.white_to_move( ) == local.white_at_bottom ? ", your turn" : ", their turn";
			}
		}
		else
			local.note = "could not read the browser";

		local.suggest = suggestion;
		{
			const std::lock_guard lock( gate );

			const auto got	 = local.frame > 0;
			const auto count = published.frame + ( got ? 1 : 0 );
			if ( got )
				published.bgra.swap( scratch );

			published.width			  = got ? local.width : published.width;
			published.height		  = got ? local.height : published.height;
			published.frame			  = count;
			published.squares		  = local.squares;
			published.gaps			  = seen_gaps;
			published.confidence	  = local.confidence;
			published.stable		  = local.stable;
			published.recognized	  = local.recognized;
			published.templates_ready = local.templates_ready;
			published.synced		  = local.synced;
			published.white_to_move	  = local.white_to_move;
			published.white_at_bottom = local.white_at_bottom;
			published.fen			  = local.fen;
			published.played		  = tracker.played;
			published.note			  = local.note;
			published.suggest		  = local.suggest;
		}

		loop_span.add( std::chrono::duration_cast< std::chrono::microseconds >( std::chrono::steady_clock::now( ) - loop_started ).count( ) );

		if ( ++timing_tick >= 20 )
		{
			timing_tick = 0;
			spdlog::info( "timing avg/p95 us bind {}/{} capture {}/{} copy {}/{} diff {}/{} infer {}/{} template {}/{} settle {}/{} tracker {}/{} loop {}/{} dirty {}", bind_span.average( ), bind_span.p95( ), capture_span.average( ), capture_span.p95( ), copy_span.average( ), copy_span.p95( ), diff_span.average( ), diff_span.p95( ), infer_span.average( ), infer_span.p95( ), template_span.average( ), template_span.p95( ), settle_span.average( ), settle_span.p95( ), tracker_span.average( ), tracker_span.p95( ), loop_span.average( ), loop_span.p95( ), last_dirty );
		}

		const auto now = std::chrono::steady_clock::now( );
		next		   = next_sample( now, next, std::chrono::milliseconds( 50 ) );

		if ( running.load( ) )
			std::this_thread::sleep_until( next );
	}
}
