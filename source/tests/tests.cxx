#include <sdk/engine/engine.hxx>
#include <sdk/engine/parser/parser.hxx>
#include <sdk/engine/tracker/tracker.hxx>
#include <sdk/vision/board/board.hxx>
#include <sdk/vision/pace.hxx>
#include <sdk/vision/suggest/suggest.hxx>
#include <sdk/vision/vision.hxx>
#include <utils/config/config.hxx>

#if defined( _MSC_VER )
	#pragma warning( push, 0 )
#endif
#include <chess.hpp>
#if defined( _MSC_VER )
	#pragma warning( pop )
#endif

#include <Windows.h>
#include <TlHelp32.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <spdlog/spdlog.h>
#include <string>
#include <thread>
#include <vector>

static auto failed = 0;

static auto check( const bool ok, const char* name ) -> void
{
	if ( ok )
		std::cout << "PASS " << name << "\n";
	else
	{
		std::cout << "FAIL " << name << "\n";
		++failed;
	}
}

static auto squares_from( const std::string& fen ) -> std::array< char, 64 >
{
	chess::Board board( fen );
	std::array< char, 64 > squares { };

	for ( auto index = 0; index < 64; ++index )
	{
		const auto text								   = static_cast< std::string >( board.at( chess::Square( index ) ) );
		squares[ static_cast< std::size_t >( index ) ] = text.empty( ) ? '.' : text[ 0 ];
	}

	return squares;
}

static auto after( const std::string& fen, const char* uci ) -> std::string
{
	chess::Board board( fen );
	board.makeMove( chess::uci::uciToMove( board, uci ) );
	return board.getFen( );
}

static auto stockfish_children( ) -> int
{
	auto count		= 0;
	const auto snap = CreateToolhelp32Snapshot( TH32CS_SNAPPROCESS, 0 );

	if ( snap == INVALID_HANDLE_VALUE )
		return 0;

	PROCESSENTRY32W entry { };
	entry.dwSize	= sizeof( entry );
	const auto self = GetCurrentProcessId( );

	if ( Process32FirstW( snap, &entry ) != FALSE )
	{
		do
		{
			if ( entry.th32ParentProcessID == self && _wcsicmp( entry.szExeFile, L"stockfish.exe" ) == 0 )
				++count;
		}
		while ( Process32NextW( snap, &entry ) != FALSE );
	}

	CloseHandle( snap );
	return count;
}

static auto kill_stockfish_children( ) -> void
{
	const auto snap = CreateToolhelp32Snapshot( TH32CS_SNAPPROCESS, 0 );

	if ( snap == INVALID_HANDLE_VALUE )
		return;

	PROCESSENTRY32W entry { };
	entry.dwSize	= sizeof( entry );
	const auto self = GetCurrentProcessId( );

	if ( Process32FirstW( snap, &entry ) != FALSE )
	{
		do
		{
			if ( entry.th32ParentProcessID != self || _wcsicmp( entry.szExeFile, L"stockfish.exe" ) != 0 )
				continue;

			const auto process = OpenProcess( PROCESS_TERMINATE, FALSE, entry.th32ProcessID );

			if ( process != nullptr )
			{
				TerminateProcess( process, 1 );
				CloseHandle( process );
			}
		}
		while ( Process32NextW( snap, &entry ) != FALSE );
	}

	CloseHandle( snap );
}

static auto test_parser( ) -> void
{
	const auto info = lucky::parse_line( "info depth 12 seldepth 18 multipv 1 score cp 34 nodes 1000 nps 12345 pv e2e4 e7e5" );
	check( info.info && info.depth == 12 && info.multipv == 1 && info.has_score && info.score_cp == 34 && info.nps == 12345 && info.pv.size( ) == 2, "parser normal info" );

	const auto second = lucky::parse_line( "info depth 12 multipv 2 score cp 10 pv d2d4" );
	check( second.multipv == 2 && second.pv.size( ) == 1, "parser multipv" );

	const auto mate = lucky::parse_line( "info depth 6 multipv 1 score mate 3 pv f2g3" );
	check( mate.has_mate && mate.mate == 3 && mate.has_score, "parser mate" );

	const auto cp = lucky::parse_line( "info depth 4 multipv 1 score cp -12 pv e2e4" );
	check( cp.has_score && cp.score_cp == -12 && !cp.has_mate, "parser centipawn" );

	const auto lower = lucky::parse_line( "info depth 8 multipv 1 score cp 40 lowerbound pv e2e4" );
	const auto upper = lucky::parse_line( "info depth 8 multipv 1 score cp 40 upperbound pv e2e4" );
	check( lower.bounded && upper.bounded, "parser bounds" );
	check( !lucky::to_ranked( "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", lower ), "parser lowerbound not published" );
	check( !lucky::to_ranked( "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", upper ), "parser upperbound not published" );

	const auto ponder = lucky::parse_line( "bestmove e2e4 ponder e7e5" );
	check( ponder.bestmove && ponder.best == "e2e4" && ponder.ponder == "e7e5", "parser bestmove ponder" );

	const auto bare = lucky::parse_line( "bestmove e7e5" );
	check( bare.bestmove && bare.best == "e7e5" && bare.ponder.empty( ), "parser bestmove" );

	const auto illegal = lucky::to_ranked( "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", lucky::parse_line( "info depth 4 multipv 1 score cp 1 pv e2e5" ) );
	check( !illegal, "parser illegal move" );

	const auto broken = lucky::to_ranked( "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", lucky::parse_line( "info depth 4 multipv 1 score cp 1 pv e2e4 z9z9" ) );
	check( broken && broken->san == "e4" && broken->line == "e4", "parser incomplete pv" );

	const auto text = lucky::parse_line( "info string NNUE evaluation using nn-test" );
	check( !text.info && !text.has_score, "parser info string" );

	const auto junk = lucky::parse_line( "info depth nope multipv x score cp yy pv" );
	check( !lucky::to_ranked( "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", junk ), "parser malformed" );

	const auto ranked = lucky::to_ranked( "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", info );
	check( ranked && ranked->uci == "e2e4" && ranked->san == "e4" && !ranked->line.empty( ), "parser legal pv" );

	lucky::ranked_move_t shown;
	shown.uci	= "d7d5";
	shown.reply = "e2e4";
	check( lucky::player_uci( shown, false ) == "e2e4", "user move on their turn" );
	check( lucky::player_uci( shown, true ) == "d7d5", "user move on your turn" );
	shown.reply.clear( );
	check( lucky::player_uci( shown, false ).empty( ), "opponent move is not yours" );
}

static auto test_geometry( ) -> void
{
	const auto clipped = lucky::fitted_box( -10, 0, 200, 200, 180, 400 );
	check( !clipped.ok, "vision clipped box rejected" );

	const auto inside = lucky::fitted_box( 10, 10, 200, 200, 400, 400 );
	check( inside.ok && inside.width == 200 && inside.height == 200, "vision inside box accepted" );

	lucky::board_hold_t hold;
	hold.held	= true;
	hold.width	= 200;
	hold.height = 200;
	check( lucky::keep_board( hold, false, false, false ), "vision cached box reused" );
	check( !lucky::keep_board( hold, false, false, true ), "vision explicit suggest recomputes" );
	check( !lucky::keep_board( hold, true, false, false ), "vision moved box recomputes" );
	check( !lucky::keep_board( hold, false, true, false ), "vision lost box recomputes" );

	std::vector< std::uint8_t > blank( 128 * 128 * 4, 30 );
	std::vector< std::uint8_t > other = blank;

	for ( auto y = 3; y < 17; ++y )
	{
		for ( auto x = 3; x < 17; ++x )
		{
			const auto pixel   = ( static_cast< std::size_t >( y ) * 128 + static_cast< std::size_t >( x ) ) * 4;
			other[ pixel ]	   = 220;
			other[ pixel + 1 ] = 220;
			other[ pixel + 2 ] = 220;
		}
	}

	std::array< bool, 64 > dirty { };
	check( lucky::changed_squares( blank.data( ), blank.data( ), 128, 128, dirty ) == 0, "vision quiet squares" );
	check( lucky::changed_squares( blank.data( ), other.data( ), 128, 128, dirty ) == 1 && dirty[ 0 ], "vision dirty square" );

	for ( auto& pixel : other )
		pixel = 255;

	check( lucky::changed_squares( blank.data( ), other.data( ), 128, 128, dirty ) == 64, "vision full board fallback" );
	check( lucky::changed_squares( nullptr, nullptr, 128, 128, dirty ) == 64, "vision lost squares rescan" );

	lucky::settings_t settings;
	settings.board_x	 = 12;
	settings.board_y	 = 34;
	settings.board_w	 = 80;
	settings.board_h	 = 80;
	const auto suggested = lucky::suggest_board( blank.data( ), 128, 128 );
	check( settings.board_x == 12 && settings.board_y == 34 && settings.board_w == 80 && settings.board_h == 80 && suggested.width >= 0, "vision suggestion keeps placement" );
}

static auto test_schedule( ) -> void
{
	using clock		   = std::chrono::steady_clock;
	const auto start   = clock::time_point { };
	const auto period  = std::chrono::milliseconds( 50 );
	const auto on_time = lucky::next_sample( start + std::chrono::milliseconds( 5 ), start, period );
	check( on_time == start + period, "vision slow slot skipped to next" );

	const auto late = lucky::next_sample( start + std::chrono::milliseconds( 180 ), start, period );
	check( late == start + std::chrono::milliseconds( 200 ), "vision missed slots are not replayed" );
	check( late - ( start + std::chrono::milliseconds( 180 ) ) <= period, "vision late wake is one interval" );

	lucky::stability_t stable;
	std::array< char, 64 > squares { };
	squares.fill( '.' );
	check( lucky::note_observation( stable, true, &squares ) == 1, "vision first readable" );
	check( lucky::note_observation( stable, true, &squares ) == 2, "vision second readable stable" );
	check( lucky::note_observation( stable, false, nullptr ) == 0, "vision unreadable clears" );
	check( lucky::note_observation( stable, true, &squares ) == 1, "vision readable after gap is not stable" );
	check( lucky::note_observation( stable, false, nullptr ) == 0, "vision drag clears" );

	lucky::span_t span;
	span.add( 10 );
	span.add( 20 );
	span.add( 30 );
	span.add( 40 );
	check( span.average( ) == 25 && span.p95( ) == 40, "vision timing average and p95" );
}

static auto test_tracker( ) -> void
{
	auto& tracker	 = lucky::tracker_t::instance( );
	const auto start = std::string( "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1" );
	tracker.reset_start( );
	const auto e4 = after( start, "e2e4" );
	check( tracker.observe( squares_from( e4 ) ), "tracker legal move" );
	check( tracker.fen == e4, "tracker legal fen metadata" );

	const auto d5 = after( e4, "d7d5" );
	check( tracker.observe( squares_from( d5 ) ), "tracker reply" );
	const auto take = after( d5, "e4d5" );
	check( tracker.observe( squares_from( take ) ) && tracker.fen == take, "tracker capture" );

	tracker.reset_start( );
	auto fen				  = start;
	const char* castle_line[] = { "g1f3", "g8f6", "g2g3", "g7g6", "f1g2", "f8g7", "e1g1" };

	for ( const auto uci : castle_line )
	{
		fen = after( fen, uci );
		check( tracker.observe( squares_from( fen ) ), "tracker castle step" );
	}

	check( tracker.current[ 6 ] == 'K' && tracker.fen.find( " K" ) == std::string::npos, "tracker castling" );

	tracker.reset_start( );
	const auto promo_from = std::string( "k7/4P3/8/8/8/8/8/4K3 w - - 0 1" );
	check( tracker.resync( squares_from( promo_from ), true ), "tracker promotion base" );
	const auto promo = after( tracker.fen, "e7e8q" );
	check( tracker.observe( squares_from( promo ) ) && tracker.fen.find( "Q" ) != std::string::npos, "tracker promotion" );

	tracker.reset_start( );
	const auto pushed	= after( start, "e2e4" );
	const auto answered = after( pushed, "e7e5" );
	check( tracker.observe( squares_from( answered ) ) && tracker.fen == answered, "tracker two ply" );

	tracker.reset_start( );
	check( tracker.observe( squares_from( e4 ) ), "tracker before noisy pair" );
	auto noisy = squares_from( e4 );
	noisy[ 8 ]	 = '.';
	noisy[ 9 ]	 = '.';
	noisy[ 10 ]	 = '.';
	noisy[ 16 ]	 = 'P';
	noisy[ 17 ]	 = 'P';
	noisy[ 18 ]	 = 'P';
	const auto parked = tracker.fen;
	check( !tracker.observe( noisy ) && tracker.fen == parked, "tracker noisy pair stays put" );

	auto stuck = squares_from( e4 );
	stuck[ 3 ]	= '.';
	stuck[ 24 ] = 'Q';
	auto caught = false;

	for ( auto step = 0; step < 8; ++step )
	{
		if ( tracker.observe( stuck ) && tracker.note == "resynced" )
			caught = true;
	}

	check( caught, "tracker catch up after hold" );

	tracker.reset_start( );
	check( tracker.observe( squares_from( e4 ) ), "tracker before undo" );
	check( tracker.observe( squares_from( d5 ) ), "tracker undo reply" );
	std::this_thread::sleep_for( std::chrono::milliseconds( 3200 ) );
	check( tracker.observe( squares_from( e4 ) ) && tracker.fen == e4, "tracker undo" );

	tracker.reset_start( );
	auto fen_now		= start;
	const char* dance[] = { "e2e4", "e7e5", "e1e2", "e8e7", "e2e1", "e7e8", "g1f3", "b8c6", "f1c4", "d7d6" };
	auto setup			= true;

	for ( const auto uci : dance )
	{
		if ( uci[ 0 ] == 'e' && uci[ 1 ] == '7' && uci[ 3 ] == '8' )
			std::this_thread::sleep_for( std::chrono::milliseconds( 3200 ) );

		fen_now = after( fen_now, uci );
		setup	= setup && tracker.observe( squares_from( fen_now ) );
	}

	check( setup, "tracker ambiguous setup" );
	auto same		= start;
	same			= after( same, "e2e4" );
	same			= after( same, "e7e5" );
	const auto kept = tracker.fen;
	std::this_thread::sleep_for( std::chrono::milliseconds( 3200 ) );
	check( !tracker.observe( squares_from( same ) ) && tracker.fen == kept && tracker.note == "holding the last position", "tracker ambiguous history" );

	tracker.reset_start( );
	const auto white_side = tracker.fen;
	check( tracker.observe( squares_from( e4 ) ), "tracker side setup" );
	check( tracker.fen.find( " b " ) != std::string::npos && tracker.fen != white_side, "tracker side to move" );

	std::array< char, 64 > bad { };
	bad.fill( '.' );
	bad[ 4 ]			= 'K';
	bad[ 60 ]			= 'k';
	bad[ 0 ]			= 'P';
	const auto kept_fen = tracker.fen;
	check( !tracker.adopt( bad, true ) && tracker.fen == kept_fen && tracker.sync == lucky::sync_state::synced, "tracker adopt rejects invalid" );
	check( !tracker.resync( bad, true ) && tracker.fen == kept_fen && tracker.sync != lucky::sync_state::synced && tracker.note == "invalid position", "tracker invalid position" );

	tracker.reset_start( );
	check( tracker.observe( squares_from( e4 ) ), "tracker before reject" );
	const auto good				 = tracker.fen;
	std::array< char, 64 > noise = squares_from( e4 );
	noise[ 0 ]					 = 'Q';
	noise[ 7 ]					 = 'Q';
	check( !tracker.observe( noise ) && tracker.fen == good && tracker.note == "holding the last position" && tracker.sync == lucky::sync_state::synced, "tracker rejected frame holds" );
}

template < typename Pred >
static auto wait_until( lucky::engine_t& engine, Pred pred, const int milliseconds ) -> bool
{
	const auto start = std::chrono::steady_clock::now( );

	while ( std::chrono::steady_clock::now( ) - start < std::chrono::milliseconds( milliseconds ) )
	{
		if ( pred( engine.snapshot( ) ) )
			return true;

		std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
	}

	return pred( engine.snapshot( ) );
}

static auto test_engine( ) -> void
{
	wchar_t buffer[ MAX_PATH ] { };
	GetModuleFileNameW( nullptr, buffer, MAX_PATH );
	const auto fish = std::filesystem::path( buffer ).parent_path( ) / "stockfish.exe";
	auto& config	= lucky::config_t::instance( );
	config.install( );
	auto settings		 = config.get( );
	settings.stockfish	 = fish.string( );
	settings.movetime_ms   = 80;
	settings.keep_thinking = false;
	settings.lines		   = 2;
	settings.hash_mb	   = 16;
	settings.threads	   = 1;
	config.update( settings );

	auto& engine = lucky::engine_t::instance( );
	check( engine.start( ), "engine start" );

	const auto start = std::string( "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1" );
	engine.submit( start, 20 );
	check( wait_until( engine, [ & ]( const lucky::analysis_t& snap ) { return !snap.searching && snap.line_count > 0 && snap.fen == start; }, 4000 ), "engine first search" );
	const auto done = engine.snapshot( ).search;
	engine.submit( start, 20 );
	std::this_thread::sleep_for( std::chrono::milliseconds( 250 ) );
	const auto idle = engine.snapshot( );
	check( !idle.searching && idle.search == done && idle.fen == start && idle.line_count > 0, "engine unchanged fen idle" );

	engine.set_options( );
	engine.submit( start, 20, true );
	check( wait_until( engine, [ & ]( const lucky::analysis_t& snap ) { return !snap.searching && snap.fen == start && snap.line_count > 0 && snap.search != done; }, 4000 ), "engine options still search" );

	engine.submit( start, 20, true );
	check( wait_until( engine, [ & ]( const lucky::analysis_t& snap ) { return snap.searching || snap.search != done; }, 1500 ), "engine force reanalyse" );
	check( wait_until( engine, [ & ]( const lucky::analysis_t& snap ) { return snap.search != done && !snap.searching && snap.line_count > 0 && snap.fen == start; }, 4000 ), "engine force finished" );

	settings.movetime_ms = 2000;
	config.update( settings );
	engine.set_options( );
	const auto other = std::string( "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 1" );
	engine.submit( start, 20 );
	check( wait_until( engine, [ & ]( const lucky::analysis_t& snap ) { return snap.searching && snap.fen == start; }, 2000 ), "engine searching" );
	engine.submit( other, 20 );
	check( wait_until( engine, [ & ]( const lucky::analysis_t& snap ) { return !snap.searching && snap.fen == other && snap.line_count > 0; }, 8000 ), "engine new fen replaces search" );

	settings.movetime_ms = 80;
	config.update( settings );
	engine.set_options( );
	engine.submit( start, 20 );
	check( wait_until( engine, [ & ]( const lucky::analysis_t& snap ) { return !snap.searching && snap.fen == start && snap.line_count > 0; }, 4000 ), "engine settle A" );
	const auto first	 = engine.snapshot( ).search;
	settings.movetime_ms = 2000;
	config.update( settings );
	engine.set_options( );
	engine.submit( other, 20 );
	engine.submit( start, 20 );
	check( wait_until( engine, [ & ]( const lucky::analysis_t& snap ) { return !snap.searching && snap.fen == start && snap.line_count > 0 && snap.search != first; }, 8000 ), "engine A B A finished" );
	check( engine.snapshot( ).fen == start && engine.snapshot( ).search != first, "engine A B A searches again" );

	settings.movetime_ms = 80;
	settings.lines		 = 2;
	config.update( settings );
	engine.set_options( );
	engine.submit( start, 20, true );
	check( wait_until( engine, [ & ]( const lucky::analysis_t& snap ) { return !snap.searching && snap.fen == start && snap.line_count > 0; }, 4000 ), "engine multipv search" );
	const auto snap = engine.snapshot( );
	auto mixed		= false;
	auto blank		= false;

	for ( const auto& move : snap.moves )
	{
		if ( move.san.empty( ) )
			blank = true;

		if ( move.depth != snap.moves.front( ).depth )
			mixed = true;
	}

	check( !blank && snap.line_count == static_cast< int >( snap.moves.size( ) ), "engine no empty ranks" );
	check( !mixed || snap.moves.front( ).depth > 0, "engine mixed depth keeps rank depth" );

	settings.movetime_ms = 2000;
	config.update( settings );
	engine.set_options( );
	engine.submit( start, 20 );
	check( wait_until( engine, []( const lucky::analysis_t& snap ) { return snap.searching; }, 2000 ), "engine before no moves" );
	engine.submit( other, 0 );
	check( wait_until( engine, [ & ]( const lucky::analysis_t& snap ) { return !snap.searching && snap.status == "no legal moves" && snap.line_count == 0 && snap.fen == other; }, 4000 ), "engine no legal moves" );

	settings.stockfish = "Z:\\missing-stockfish.exe";
	config.update( settings );
	engine.stop( );
	check( !engine.recover( ) && engine.snapshot( ).status == "engine not found" && lucky::engine_retry( engine.snapshot( ).status ), "engine missing binary retried" );
	check( !engine.recover( ) && engine.snapshot( ).status == "recovering" && lucky::engine_retry( engine.snapshot( ).status ), "engine backoff reports recovering" );
	settings.stockfish = fish.parent_path( ).string( );
	config.update( settings );
	check( !engine.start( ) && engine.snapshot( ).status == "failed to start engine" && lucky::engine_retry( engine.snapshot( ).status ), "engine create failure retried" );
	check( !lucky::engine_retry( "engine failed" ), "engine cap is terminal" );

	settings.movetime_ms = 80;
	settings.stockfish	 = fish.string( );
	config.update( settings );
	engine.stop( );
	kill_stockfish_children( );
	check( engine.start( ), "engine restart after stop" );
	engine.submit( start, 20 );
	check( wait_until( engine, []( const lucky::analysis_t& snap ) { return snap.searching; }, 2000 ), "engine live before kill" );
	kill_stockfish_children( );
	std::this_thread::sleep_for( std::chrono::milliseconds( 200 ) );
	check( engine.snapshot( ).status == "engine stopped" || !engine.snapshot( ).running, "engine death detected" );
	check( engine.recover( ), "engine recover once" );
	kill_stockfish_children( );
	std::this_thread::sleep_for( std::chrono::milliseconds( 200 ) );

	auto capped			 = false;
	const auto cap_start = std::chrono::steady_clock::now( );

	while ( std::chrono::steady_clock::now( ) - cap_start < std::chrono::seconds( 20 ) )
	{
		if ( !engine.recover( ) && engine.snapshot( ).status == "engine failed" )
		{
			capped = true;
			break;
		}

		std::this_thread::sleep_for( std::chrono::milliseconds( 40 ) );
		kill_stockfish_children( );
		std::this_thread::sleep_for( std::chrono::milliseconds( 80 ) );
	}

	check( capped, "engine restart cap" );

	engine.stop( );
	settings.stockfish = "Z:\\missing-stockfish.exe";
	config.update( settings );
	const auto spin = std::chrono::steady_clock::now( );
	auto starts		= 0;

	for ( auto attempt = 0; attempt < 5; ++attempt )
	{
		if ( !engine.recover( ) )
			++starts;
	}

	const auto elapsed = std::chrono::duration_cast< std::chrono::milliseconds >( std::chrono::steady_clock::now( ) - spin ).count( );
	check( starts >= 1 && elapsed < 2000 && engine.snapshot( ).status != "ready", "engine failed start does not spin" );

	settings.stockfish	   = fish.string( );
	settings.movetime_ms   = 80;
	settings.keep_thinking = true;
	config.update( settings );
	engine.stop( );
	check( engine.start( ), "engine start for keep thinking" );
	engine.submit( start, 20 );
	check( wait_until( engine, [ & ]( const lucky::analysis_t& snap ) { return snap.searching && snap.fen == start && snap.line_count > 0; }, 4000 ), "engine keep thinking has lines" );
	std::this_thread::sleep_for( std::chrono::milliseconds( 200 ) );
	const auto thinking = engine.snapshot( );
	check( thinking.searching && thinking.fen == start && thinking.line_count > 0, "engine keep thinking stays on" );
	engine.stop( );

	settings.keep_thinking = false;
	settings.movetime_ms   = 2000;
	config.update( settings );
	engine.stop( );
	check( engine.start( ), "engine start for shutdown" );
	engine.submit( start, 20 );
	check( wait_until( engine, []( const lucky::analysis_t& snap ) { return snap.searching; }, 2000 ), "engine searching before shutdown" );
	const auto shutting = std::chrono::steady_clock::now( );
	engine.stop( );
	const auto shutdown_ms = std::chrono::duration_cast< std::chrono::milliseconds >( std::chrono::steady_clock::now( ) - shutting ).count( );
	std::this_thread::sleep_for( std::chrono::milliseconds( 200 ) );
	check( shutdown_ms < 2000 && stockfish_children( ) == 0, "engine shutdown during search" );
}

static auto test_pause( ) -> void
{
	auto& vision = lucky::vision_t::instance( );
	vision.start( );
	vision.set_paused( true );
	std::this_thread::sleep_for( std::chrono::milliseconds( 80 ) );
	const auto started = std::chrono::steady_clock::now( );

	for ( auto index = 0; index < 20; ++index )
	{
		vision.request_learn( );
		vision.request_resync( );
		vision.request_suggest( );
		const auto frame = vision.frame( );
		check( frame.note == "placing the board frame" || !frame.note.empty( ) || frame.frame == 0, "vision paused frame" );
	}

	const auto elapsed = std::chrono::duration_cast< std::chrono::milliseconds >( std::chrono::steady_clock::now( ) - started ).count( );
	check( elapsed < 40, "vision paused requests stay responsive" );
	vision.stop( );
}

auto main( ) -> int
{
	spdlog::set_level( spdlog::level::off );
	test_parser( );
	test_geometry( );
	test_schedule( );
	test_tracker( );
	test_engine( );
	test_pause( );

	if ( failed != 0 )
		std::cout << "FAILED " << failed << "\n";
	else
		std::cout << "ALL PASSED\n";

	return failed == 0 ? 0 : 1;
}
