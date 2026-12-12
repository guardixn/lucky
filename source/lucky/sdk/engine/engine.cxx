#include <sdk/engine/engine.hxx>

#include <sdk/engine/parser/parser.hxx>

#include <utils/config/config.hxx>
#include <spdlog/spdlog.h>

#include <Windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <exception>
#include <optional>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <mutex>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

static auto trim_copy( std::string text ) -> std::string
{
	while ( !text.empty( ) && ( text.back( ) == '\r' || text.back( ) == ' ' || text.back( ) == '\t' ) )
		text.pop_back( );

	std::size_t start = 0;
	while ( start < text.size( ) && ( text[ start ] == ' ' || text[ start ] == '\t' ) )
		++start;

	if ( start > 0 )
		text.erase( 0, start );

	return text;
}

static auto white_to_move( const std::string_view fen ) -> bool
{
	return fen.find( " w " ) != std::string_view::npos;
}

auto lucky::engine_t::write_line( const std::string_view text ) -> bool
{
	if ( stdin_write == nullptr )
		return false;

	std::string payload( text );
	payload.push_back( '\n' );

	const std::lock_guard lock( write_gate );

	DWORD written = 0;
	const auto ok = WriteFile( stdin_write, payload.data( ), static_cast< DWORD >( payload.size( ) ), &written, nullptr );
	return ok != FALSE && written == payload.size( );
}

auto lucky::engine_t::read_some( ) -> bool
{
	if ( stdout_read == nullptr )
		return false;

	DWORD available = 0;
	if ( PeekNamedPipe( stdout_read, nullptr, 0, nullptr, &available, nullptr ) == FALSE )
		return false;

	if ( available == 0 )
		return true;

	char buffer[ 1024 ];
	const auto ask = available > sizeof( buffer ) ? static_cast< DWORD >( sizeof( buffer ) ) : available;

	DWORD got = 0;
	if ( ReadFile( stdout_read, buffer, ask, &got, nullptr ) == FALSE || got == 0 )
		return false;

	carry.append( buffer, buffer + got );
	return true;
}

auto lucky::engine_t::pop_line( std::string& out ) -> bool
{
	const auto split = carry.find( '\n' );
	if ( split == std::string::npos )
		return false;

	out = trim_copy( carry.substr( 0, split ) );
	carry.erase( 0, split + 1 );
	return true;
}

auto lucky::engine_t::wait_for( const std::string_view token, const std::uint32_t timeout_ms ) -> bool
{
	const auto deadline = GetTickCount64( ) + timeout_ms;

	for ( ;; )
	{
		std::string line;

		while ( pop_line( line ) )
		{
			if ( line == token )
				return true;
		}

		if ( GetTickCount64( ) >= deadline || !alive.load( ) )
			return false;

		if ( !read_some( ) )
			return false;

		if ( carry.find( '\n' ) == std::string::npos )
			Sleep( 10 );
	}
}

static auto engine_file( const lucky::settings_t& opt ) -> std::filesystem::path
{
	const auto directory = lucky::config_t::instance( ).directory( );

	const auto engines = directory / "engines";

	if ( opt.engine == "lc0" || opt.engine == "maia" )
		return engines / "lc0.exe";

	if ( opt.engine != "stockfish" && !opt.engine.empty( ) )
		return engines / ( opt.engine + ".exe" );

	const auto bundled = engines / "stockfish.exe";
	std::error_code bundled_error;

	if ( std::filesystem::exists( bundled, bundled_error ) )
		return bundled;

	if ( !opt.stockfish.empty( ) )
		return opt.stockfish;

	return directory / "stockfish.exe";
}

auto lucky::engine_t::send_options( const settings_t& opt, const int lines ) -> void
{
	const auto elo	   = std::clamp( opt.elo, 1320, 3190 );
	const auto threads = std::clamp( opt.threads, 1, 128 );
	const auto hash	   = std::clamp( opt.hash_mb, 1, 4096 );
	const auto multipv = std::clamp( lines, 1, max_lines );
	const auto human   = std::clamp( opt.humanization, 0, 100 );

	write_line( "setoption name Threads value " + std::to_string( threads ) );
	write_line( "setoption name MultiPV value " + std::to_string( multipv ) );

	if ( opt.engine == "lc0" || opt.engine == "maia" )
	{
		if ( !opt.lc0_net.empty( ) )
		{
			const auto file = lucky::config_t::instance( ).directory( ) / "engines" / "networks" / opt.lc0_net;
			write_line( "setoption name WeightsFile value " + file.string( ) );
		}

		return;
	}

	if ( opt.engine != "stockfish" && !opt.engine.empty( ) )
	{
		auto table	  = std::clamp( opt.hash_mb, 1, 4096 );
		auto overhead = std::clamp( opt.move_overhead, 0, 500 );

		if ( opt.engine == "berserk" )
			table = std::max( table, 2 );

		if ( opt.engine == "plentychess" )
			overhead = std::max( overhead, 10 );

		const char* overhead_name = "Move Overhead";

		if ( opt.engine == "berserk" || opt.engine == "plentychess" || opt.engine == "caissa" )
			overhead_name = "MoveOverhead";

		write_line( "setoption name Hash value " + std::to_string( table ) );
		write_line( std::string( "setoption name " ) + overhead_name + " value " + std::to_string( overhead ) );
		return;
	}

	const auto file = opt.net.empty( ) ? std::string( default_net ) : opt.net;
	const auto net	= std::filesystem::path( file ).has_parent_path( ) ? file : ( lucky::config_t::instance( ).directory( ) / "engines" / "networks" / file ).string( );

	if ( opt.uncapped && human <= 0 )
	{
		write_line( "setoption name UCI_LimitStrength value false" );
		write_line( "setoption name Skill Level value 20" );
	}
	else if ( human > 0 && opt.uncapped )
	{
		const auto skill = std::clamp( 20 - human / 5, 0, 20 );
		write_line( "setoption name UCI_LimitStrength value false" );
		write_line( "setoption name Skill Level value " + std::to_string( skill ) );
	}
	else
	{
		auto rated = elo;

		if ( human > 0 )
			rated = elo - ( elo - 1320 ) * human / 100;

		write_line( "setoption name UCI_LimitStrength value true" );
		write_line( "setoption name UCI_Elo value " + std::to_string( std::clamp( rated, 1320, 3190 ) ) );
	}

	write_line( "setoption name Hash value " + std::to_string( hash ) );
	write_line( "setoption name Move Overhead value " + std::to_string( std::clamp( opt.move_overhead, 0, 500 ) ) );

	if ( net != applied_net )
	{
		write_line( "setoption name EvalFile value " + net );
		applied_net = net;
	}
}

auto lucky::engine_t::begin_search( ) -> void
{
	settings_t opt { };
	std::string fen;

	auto lines = 1;
	auto dirty = false;

	{
		const std::lock_guard lock( gate );

		fen	  = desired_fen;
		opt	  = options;
		lines = std::clamp( opt.lines, 1, max_lines );
		desired_multipv = lines;
		dirty = options_dirty || applied_multipv != lines;

		if ( fen.empty( ) || hold_search )
			return;

		if ( dirty )
		{
			options_dirty = false;
			waiting_ready = true;
		}
	}

	if ( dirty )
	{
		send_options( opt, lines );
		{
			const std::lock_guard lock( gate );
			applied_multipv = lines;
		}

		write_line( "isready" );
		return;
	}

	write_line( "position fen " + fen );
	auto go = std::string( "go infinite" );

	if ( !opt.keep_thinking )
		go = "go movetime " + std::to_string( std::clamp( opt.movetime_ms, 50, 5000 ) );

	if ( opt.depth_limit > 0 )
		go += " depth " + std::to_string( std::clamp( opt.depth_limit, 1, 40 ) );

	if ( opt.node_limit > 0 )
		go += " nodes " + std::to_string( std::clamp( opt.node_limit, 1000, 100000000 ) );

	write_line( go );

	const std::lock_guard lock( gate );
	searching			   = true;
	stop_sent			   = false;
	active_fen			   = fen;
	analysis.searching	   = true;
	analysis.fen		   = fen;
	analysis.white_to_move = white_to_move( fen );
	analysis.line_count	   = 0;
	analysis.moves.clear( );
	analysis.depth	= 0;
	analysis.nps	= 0;
	analysis.search = ++search;
	analysis.status = "searching";
}

auto lucky::engine_t::on_line( const std::string& line ) -> void
{
	if ( line.empty( ) )
		return;

	const auto parsed = parse_line( line );
	if ( parsed.readyok )
	{
		auto go = false;
		{
			const std::lock_guard lock( gate );

			if ( !waiting_ready )
				return;

			waiting_ready = false;
			go			  = !searching && !hold_search && !desired_fen.empty( );
		}

		if ( go )
			begin_search( );

		return;
	}

	if ( parsed.bestmove )
	{
		auto restart = false;
		auto lines	 = 0;
		auto depth	 = 0;

		{
			const std::lock_guard lock( gate );

			searching		   = false;
			analysis.searching = false;

			const auto finished = analysis.fen;
			const auto keep		= !stop_sent && !hold_search && !finished.empty( ) && finished == desired_fen;

			if ( keep )
			{
				done_fen   = finished;
				done_lines = desired_multipv;
				done_valid = true;
				deaths	   = 0;
				backoff_ms = 200;
				next_retry = { };

				if ( analysis.status == "searching" )
					analysis.status = "ready";
			}

			lines	  = analysis.line_count;
			depth	  = analysis.depth;
			restart	  = !hold_search && ( stop_sent || ( !desired_fen.empty( ) && desired_fen != finished ) );
			stop_sent = false;
		}

		if ( lines > 0 )
			spdlog::info( "lines {} depth {}", lines, depth );

		if ( restart )
			begin_search( );

		return;
	}

	if ( !parsed.info )
		return;

	std::string fen;
	auto limit = 1;
	{
		const std::lock_guard lock( gate );
		fen	  = analysis.fen;
		limit = std::clamp( desired_multipv, 1, max_lines );
	}

	if ( fen.empty( ) || parsed.multipv < 1 || parsed.multipv > limit || !parsed.has_score || parsed.pv.empty( ) || parsed.bounded || parsed.depth <= 0 )
		return;

	struct slot_t
	{
		std::string key;
		ranked_move_t ranked;
		bool ready = false;
	};

	static std::string cached_fen;
	static slot_t slots[ max_lines ];

	if ( cached_fen != fen )
	{
		cached_fen = fen;

		for ( auto& slot : slots )
			slot.ready = false;
	}

	auto key = std::string( );
	for ( const auto& token : parsed.pv )
	{
		if ( !key.empty( ) )
			key.push_back( ' ' );

		key += token;
	}

	auto& slot	= slots[ parsed.multipv - 1 ];
	auto ranked = std::optional< ranked_move_t > { };

	if ( slot.ready && slot.key == key )
	{
		ranked			  = slot.ranked;
		ranked->depth	  = parsed.depth;
		ranked->score_cp  = parsed.score_cp;
		ranked->has_mate  = parsed.has_mate;
		ranked->mate	  = parsed.mate;
	}
	else
	{
		try
		{
			ranked = to_ranked( fen, parsed );
		}
		catch ( const std::exception& )
		{
			return;
		}

		if ( !ranked )
			return;

		slot.key	= std::move( key );
		slot.ranked = *ranked;
		slot.ready	= true;
	}

	const std::lock_guard lock( gate );
	if ( analysis.fen != fen )
		return;

	auto replaced = false;

	for ( auto& move : analysis.moves )
	{
		if ( move.rank != ranked->rank )
			continue;

		move	 = *ranked;
		replaced = true;
		break;
	}

	if ( !replaced )
		analysis.moves.push_back( *ranked );

	std::erase_if( analysis.moves, [ limit ]( const ranked_move_t& move ) { return move.rank < 1 || move.rank > limit; } );
	std::sort( analysis.moves.begin( ), analysis.moves.end( ), []( const ranked_move_t& left, const ranked_move_t& right ) { return left.rank < right.rank; } );

	analysis.line_count = static_cast< int >( analysis.moves.size( ) );
	analysis.depth		= analysis.moves.empty( ) ? 0 : analysis.moves.front( ).depth;

	if ( parsed.nps > 0 )
		analysis.nps = parsed.nps;
}

auto lucky::engine_t::pump( ) -> void
{
	std::deque< command_t > local;

	{
		const std::lock_guard lock( gate );
		local.swap( queue );
	}

	command_t options_command { };
	command_t go_command { };
	auto have_options = false, have_go = false, halt = false, quit = false;

	for ( auto& command : local )
	{
		if ( command.type == command_t::kind::quit )
			quit = true;
		else if ( command.type == command_t::kind::halt )
		{
			halt	= true;
			have_go = false;
		}
		else if ( command.type == command_t::kind::options )
		{
			options_command = std::move( command );
			have_options	= true;
		}
		else if ( command.type == command_t::kind::go )
		{
			go_command = std::move( command );
			have_go	   = true;
			halt	   = false;
		}
	}

	if ( quit )
	{
		alive.store( false );
		return;
	}

	auto should_stop  = false;
	auto should_start = false;
	{
		const std::lock_guard lock( gate );

		if ( have_options )
		{
			options			= std::move( options_command.options );
			options_dirty	= true;
			desired_multipv = std::clamp( options.lines, 1, max_lines );
		}

		if ( have_go )
		{
			const auto lines = std::clamp( have_options ? options.lines : go_command.multipv, 1, max_lines );

			if ( lines != desired_multipv )
				options_dirty = true;

			desired_fen		= std::move( go_command.fen );
			desired_multipv = lines;
		}

		if ( halt && !have_go )
			hold_search = true;

		if ( halt && searching && !stop_sent )
		{
			stop_sent	= true;
			should_stop = true;
		}
		else if ( ( have_options || have_go ) && searching )
		{
			if ( !stop_sent )
			{
				stop_sent	= true;
				should_stop = true;
			}
		}
		else if ( !halt && ( have_options || have_go ) && !searching && !desired_fen.empty( ) && !hold_search )
			should_start = true;
	}

	if ( should_stop )
	{
		write_line( "stop" );
		if ( have_go )
			spdlog::info( "skip" );
	}

	if ( should_start )
		begin_search( );
}

auto lucky::engine_t::finish_handshake( const bool ok, std::string status ) -> void
{
	{
		const std::lock_guard lock( gate );
		handshake_ok   = ok;
		handshake_done = true;

		analysis.running   = ok;
		analysis.searching = false;
		analysis.status	   = std::move( status );
	}

	ready.notify_all( );
}

auto lucky::engine_t::reader_main( ) -> void
{
	if ( !write_line( "uci" ) || !wait_for( "uciok", 5000 ) )
	{
		finish_handshake( false, "engine did not answer uci" );
		return;
	}

	if ( !write_line( "isready" ) || !wait_for( "readyok", 5000 ) )
	{
		finish_handshake( false, "engine was not ready" );
		return;
	}

	{
		settings_t opt { };
		auto lines = 1;

		{
			const std::lock_guard lock( gate );
			opt	  = options;
			lines = desired_multipv;
		}

		send_options( opt, lines );

		const std::lock_guard lock( gate );
		applied_multipv = std::clamp( lines, 1, max_lines );
		options_dirty	= false;
	}

	write_line( "ucinewgame" );

	if ( !write_line( "isready" ) || !wait_for( "readyok", 20000 ) )
	{
		finish_handshake( false, "engine rejected options" );
		return;
	}

	finish_handshake( true, "ready" );

	while ( alive.load( ) )
	{
		pump( );

		if ( !alive.load( ) )
			break;

		if ( !read_some( ) )
		{
			if ( alive.load( ) )
				spdlog::error( "engine stopped" );

			break;
		}

		std::string line;
		while ( pop_line( line ) )
			on_line( line );

		Sleep( 5 );
	}

	const std::lock_guard lock( gate );
	analysis.running   = false;
	analysis.searching = false;
	if ( handshake_ok )
		analysis.status = "engine stopped";
}

auto lucky::engine_t::close_process( ) -> void
{
	if ( process != nullptr )
	{
		if ( WaitForSingleObject( process, 300 ) == WAIT_TIMEOUT )
			TerminateProcess( process, 0 );

		CloseHandle( process );
		process = nullptr;
	}

	if ( process_thread != nullptr )
	{
		CloseHandle( process_thread );
		process_thread = nullptr;
	}

	if ( stdin_write != nullptr )
	{
		CloseHandle( stdin_write );
		stdin_write = nullptr;
	}

	if ( stdout_read != nullptr )
	{
		CloseHandle( stdout_read );
		stdout_read = nullptr;
	}
}

lucky::engine_t::~engine_t( )
{
	stop( );
}

auto lucky::engine_t::start( ) -> bool
{
	stop( );
	auto next = config_t::instance( ).get( );
	const auto path = engine_file( next );
	std::error_code error;
	const auto full = std::filesystem::absolute( path, error );
	if ( error || !std::filesystem::exists( full ) )
	{
		const std::lock_guard lock( gate );
		analysis		 = { };
		analysis.status	 = "engine not found";
		analysis.running = false;
		this->options	 = next;
		return false;
	}

	SECURITY_ATTRIBUTES security { };
	security.nLength		= sizeof( security );
	security.bInheritHandle = TRUE;

	HANDLE child_out_read  = nullptr;
	HANDLE child_out_write = nullptr;
	HANDLE child_in_read   = nullptr;
	HANDLE child_in_write  = nullptr;
	if ( CreatePipe( &child_out_read, &child_out_write, &security, 0 ) == FALSE )
	{
		const std::lock_guard lock( gate );
		analysis.status	 = "failed to start engine";
		analysis.running = false;
		return false;
	}

	if ( CreatePipe( &child_in_read, &child_in_write, &security, 0 ) == FALSE )
	{
		CloseHandle( child_out_read );
		CloseHandle( child_out_write );
		const std::lock_guard lock( gate );
		analysis.status	 = "failed to start engine";
		analysis.running = false;
		return false;
	}

	SetHandleInformation( child_out_read, HANDLE_FLAG_INHERIT, 0 );
	SetHandleInformation( child_in_write, HANDLE_FLAG_INHERIT, 0 );

	STARTUPINFOW startup { };
	startup.cb			= sizeof( startup );
	startup.dwFlags		= STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
	startup.wShowWindow = SW_HIDE;
	startup.hStdInput	= child_in_read;
	startup.hStdOutput	= child_out_write;
	startup.hStdError	= child_out_write;

	auto command = L"\"" + full.wstring( ) + L"\"";
	std::vector< wchar_t > buffer( command.begin( ), command.end( ) );
	buffer.push_back( L'\0' );

	const auto work = full.parent_path( );
	PROCESS_INFORMATION info { };
	const auto created = CreateProcessW( nullptr, buffer.data( ), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, work.c_str( ), &startup, &info );
	CloseHandle( child_out_write );
	CloseHandle( child_in_read );
	if ( created == FALSE )
	{
		CloseHandle( child_out_read );
		CloseHandle( child_in_write );
		const std::lock_guard lock( gate );
		analysis.status = "failed to start engine";
		return false;
	}

	process		   = info.hProcess;
	process_thread = info.hThread;
	stdin_write	   = child_in_write;
	stdout_read	   = child_out_read;
	this->options  = next;
	options_dirty  = true;
	desired_fen.clear( );
	desired_multipv = std::clamp( next.lines, 1, max_lines );
	applied_multipv = 0;
	applied_net.clear( );
	searching	  = false;
	stop_sent	  = false;
	waiting_ready = false;
	carry.clear( );
	handshake_done = false;
	handshake_ok   = false;
	alive.store( true );

	{
		const std::lock_guard lock( gate );
		queue.clear( );
		analysis		= { };
		analysis.status = "starting";
	}

	reader = std::thread( [ this ]( ) { reader_main( ); } );

	{
		std::unique_lock lock( gate );
		ready.wait_for( lock, std::chrono::seconds( 8 ), [ this ]( ) { return handshake_done; } );
	}

	if ( !handshake_ok )
	{
		stop( );
		const std::lock_guard lock( gate );

		if ( analysis.status.empty( ) || analysis.status == "starting" || analysis.status == "engine stopped" )
			analysis.status = "engine failed to start";

		return false;
	}

	return true;
}

auto lucky::engine_t::stop( ) -> void
{
	if ( alive.load( ) && stdin_write != nullptr )
		write_line( "quit" );

	alive.store( false );
	if ( reader.joinable( ) )
		reader.join( );

	close_process( );
	handshake_ok   = false;
	handshake_done = false;
	searching	   = false;

	const std::lock_guard lock( gate );
	queue.clear( );
	analysis.running   = false;
	analysis.searching = false;
}

auto lucky::engine_t::set_options( ) -> void
{
	auto next = config_t::instance( ).get( );
	if ( next.stockfish.empty( ) )
		next.stockfish = ( config_t::instance( ).directory( ) / "engines" / "stockfish.exe" ).string( );

	const std::lock_guard lock( gate );
	this->options	= next;
	desired_multipv = std::clamp( next.lines, 1, max_lines );

	if ( !handshake_ok )
		return;

	command_t command;
	command.type	= command_t::kind::options;
	command.options = next;
	queue.push_back( std::move( command ) );
}

auto lucky::engine_t::recover( ) -> bool
{
	{
		const std::lock_guard lock( gate );

		if ( deaths >= 5 )
		{
			analysis.status = "engine failed";
			return false;
		}

		const auto now = std::chrono::steady_clock::now( );

		if ( now < next_retry )
		{
			analysis.status = "recovering";
			return false;
		}

		++deaths;
		next_retry = now + std::chrono::milliseconds( backoff_ms );
		backoff_ms = std::min( 3200, backoff_ms * 2 );
	}

	return start( );
}

auto lucky::engine_t::submit( std::string fen, const int legal_moves, const bool force ) -> void
{
	const std::lock_guard lock( gate );
	if ( !handshake_ok )
		return;

	if ( legal_moves <= 0 )
	{
		hold_search			= true;
		done_valid			= false;
		desired_fen			= fen;
		analysis.status		= "no legal moves";
		analysis.searching	= false;
		analysis.fen		= std::move( fen );
		analysis.line_count = 0;
		analysis.moves.clear( );

		if ( searching )
		{
			command_t command;
			command.type = command_t::kind::halt;
			queue.push_back( std::move( command ) );
		}

		return;
	}

	const auto lines = std::clamp( options.lines, 1, max_lines );
	if ( fen != desired_fen || lines != desired_multipv || force )
		done_valid = false;

	if ( !force && done_valid && fen == done_fen && lines == done_lines && !searching && desired_fen == fen )
		return;

	if ( !force && searching && active_fen == fen && lines == desired_multipv && desired_fen == fen && !stop_sent )
		return;

	hold_search		= false;
	desired_fen		= fen;
	desired_multipv = lines;

	command_t command;
	command.type	= command_t::kind::go;
	command.fen		= std::move( fen );
	command.multipv = lines;
	queue.push_back( std::move( command ) );
}

auto lucky::engine_t::snapshot( ) const -> analysis_t
{
	const std::lock_guard lock( gate );
	return analysis;
}
