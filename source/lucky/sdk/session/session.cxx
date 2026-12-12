#include "session.hxx"

#include <sdk/vision/capture/capture.hxx>
#include <sdk/engine/engine.hxx>
#include <sdk/engine/tracker/tracker.hxx>
#include <sdk/vision/region/region.hxx>
#include <sdk/render/render.hxx>
#include <sdk/render/arrows/arrows.hxx>
#include <sdk/render/pages/ui.hxx>
#include <sdk/vision/vision.hxx>
#include <utils/config/config.hxx>
#include <spdlog/spdlog.h>

#include <Windows.h>
#include <commdlg.h>

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

static auto key_hit( const int key, bool& down ) -> bool
{
	const auto now = ( GetAsyncKeyState( key ) & 0x8000 ) != 0;
	const auto hit = now && !down;
	down		   = now;
	return hit;
}

auto lucky::session_t::run( void* instance ) -> int
{
	auto& config = config_t::instance( );
	config.install( );

	const auto directory = config.directory( );
	auto settings		 = config.get( );
	const auto resolved	 = settings.stockfish.empty( ) ? ( directory / "stockfish.exe" ).string( ) : settings.stockfish;

	auto& engine = engine_t::instance( );

	if ( !engine.start( ) )
		spdlog::error( "{}", engine.snapshot( ).status );
	else
		spdlog::info( "engine ready at {}", resolved );

	auto& renderer = renderer_t::instance( );

	if ( !renderer.create( instance, settings.always_on_top ) )
	{
		spdlog::error( "failed to create the window" );
		engine.stop( );
		return 1;
	}

	auto& vision = vision_t::instance( );
	vision.start( );
	auto& arrows = arrows_t::instance( );

	if ( !arrows.create( instance ) )
		spdlog::error( "failed to create the board arrows" );

	if ( settings.has_board && settings.window_process.empty( ) )
	{
		const auto target = window_at( settings.board_x + settings.board_w / 2, settings.board_y + settings.board_h / 2 );
		const auto inside = target.handle != nullptr && !target.process.empty( ) && settings.board_x >= target.origin_x - 8 && settings.board_y >= target.origin_y - 8 && settings.board_x + settings.board_w <= target.origin_x + target.width + 8 && settings.board_y + settings.board_h <= target.origin_y + target.height + 8;

		if ( inside )
		{
			settings.board_x -= target.origin_x;
			settings.board_y -= target.origin_y;
			settings.window_process = target.process;
			vision.watch( target.handle );
			config.update( settings );
			config.save( );
			spdlog::info( "browser {}", target.process );
		}
		else if ( target.handle != nullptr )
			spdlog::info( "window {} does not contain the board", target.process );
		else
			spdlog::info( "no window under the board" );
	}
	else if ( !settings.window_process.empty( ) )
	{
		const auto target = window_find( settings.window_process );

		if ( target.handle != nullptr )
			vision.watch( target.handle );
	}

	analysis_t held { };
	analysis_t finished { };
	std::uint64_t last_frame = 0;
	char path_text[ 520 ] { };
	std::snprintf( path_text, sizeof( path_text ), "%s", resolved.c_str( ) );
	std::vector< std::uint8_t > pixels;
	auto pixel_width  = 0;
	auto pixel_height = 0;
	auto insert_down  = ( GetAsyncKeyState( VK_INSERT ) & 0x8000 ) != 0;
	auto home_down	  = ( GetAsyncKeyState( VK_HOME ) & 0x8000 ) != 0;

	while ( renderer.begin_frame( ) )
	{
		const auto insert = key_hit( VK_INSERT, insert_down );
		const auto home	  = key_hit( VK_HOME, home_down );
		const auto frame  = vision_t::instance( ).frame( );

		if ( frame.frame != last_frame && !frame.bgra.empty( ) )
		{
			pixels		 = frame.bgra;
			pixel_width	 = frame.width;
			pixel_height = frame.height;
			last_frame	 = frame.frame;
			renderer.update_preview( pixels.data( ), pixel_width, pixel_height );
		}

		const auto snap = engine.snapshot( );

		if ( engine_retry( snap.status ) )
		{
			const auto path = settings.stockfish.empty( ) ? resolved : settings.stockfish;

			if ( !engine.recover( ) )
			{
				const auto after = engine.snapshot( ).status;

				if ( after != "recovering" )
					spdlog::error( "{}", after );
			}
			else
			{
				spdlog::info( "engine ready at {}", path );
				auto& tracker = tracker_t::instance( );

				if ( tracker.sync == sync_state::synced )
					engine.submit( tracker.fen, tracker.legal_count( ) );
			}
		}

		if ( snap.line_count > 0 )
		{
			const auto new_position = held.fen != snap.fen;
			const auto fuller		= snap.line_count >= held.line_count && snap.depth >= held.depth;
			const auto complete		= !snap.searching && snap.search != 0 && snap.search != held.search;

			if ( new_position || fuller || complete )
				held = snap;
		}

		if ( snap.line_count > 0 && !snap.searching && snap.search != 0 && snap.search != finished.search )
			finished = snap;
		else if ( settings.keep_thinking && snap.line_count > 0 && snap.fen == frame.fen && ( finished.fen != snap.fen || snap.depth > finished.depth ) )
			finished = snap;

		view_t view;
		view.config			  = &settings;
		view.live			  = &snap;
		view.shown			  = settings.final_only ? &finished : &held;
		view.final_only		  = settings.final_only;
		view.note			  = frame.note.empty( ) ? snap.status : frame.note;
		view.fen			  = frame.fen;
		view.played			  = frame.played;
		view.suggest		  = frame.suggest;
		view.confidence		  = frame.confidence;
		view.squares		  = frame.squares;
		view.gaps			  = frame.gaps;
		view.white_at_bottom  = frame.white_at_bottom;
		view.stable			  = frame.stable;
		view.synced			  = frame.synced;
		view.templates_ready  = frame.templates_ready;
		view.preview		  = renderer.preview( );
		view.preview_width	  = renderer.preview_width( );
		view.preview_height	  = renderer.preview_height( );
		view.engine_path	  = path_text;
		view.engine_path_size = static_cast< int >( sizeof( path_text ) );

		actions_t actions;

		if ( renderer.drawing( ) )
		{
			draw( view, actions );
			renderer.end_frame( );
		}

		if ( insert )
			renderer.set_shown( !renderer.shown( ) );

		auto show_arrows = renderer.shown( ) && settings.has_board && settings.board_w >= 64 && settings.board_h >= 64 && !settings.window_process.empty( );
		void* above		 = nullptr;
		auto arrow_x	 = 0;
		auto arrow_y	 = 0;

		if ( show_arrows )
		{
			auto open = window_bind( vision.watched( ), settings.window_process );

			if ( open.handle == nullptr )
				open = window_find( settings.window_process );

			if ( open.handle == nullptr || IsIconic( static_cast< HWND >( open.handle ) ) )
				show_arrows = false;
			else
			{
				above	= open.handle;
				arrow_x = open.origin_x + settings.board_x;
				arrow_y = open.origin_y + settings.board_y;
			}
		}

		if ( frame.recognized && frame.stable )
			settings.white_at_bottom = frame.white_at_bottom;

		const auto oriented = frame.recognized ? frame.white_at_bottom : settings.white_at_bottom;
		const auto* shown	= shown_analysis( view );
		const auto ours		= shown == nullptr || shown->white_to_move == oriented;
		arrows.present( show_arrows, above, arrow_x, arrow_y, settings.board_w, settings.board_h, shown, oriented, settings.show_reply, ours );

		if ( settings.always_on_top && renderer.shown( ) )
			renderer.set_topmost( true );

		if ( home || actions.select_board )
		{
			arrows.present( false, nullptr, 0, 0, 0, 0, nullptr, true, false, true );
			const auto was_shown = renderer.shown( );
			renderer.set_shown( false );
			vision_t::instance( ).set_paused( true );
			Sleep( 50 );
			rect_t current { };

			if ( settings.has_board )
			{
				auto open = window_bind( vision.watched( ), settings.window_process );

				if ( open.handle == nullptr )
					open = window_find( settings.window_process );

				if ( open.handle != nullptr )
				{
					current.x	   = open.origin_x + settings.board_x;
					current.y	   = open.origin_y + settings.board_y;
					current.width  = settings.board_w;
					current.height = settings.board_h;
				}
				else if ( settings.window_process.empty( ) )
				{
					current.x	   = settings.board_x;
					current.y	   = settings.board_y;
					current.width  = settings.board_w;
					current.height = settings.board_h;
				}
			}

			if ( const auto rect = place_bounds( instance, current ) )
			{
				const auto target = window_at( rect->x + rect->width / 2, rect->y + rect->height / 2 );

				if ( target.handle == nullptr || target.process.empty( ) )
					spdlog::error( "board frame is not on a window" );
				else
				{
					settings.has_board		= true;
					settings.board_x		= rect->x - target.origin_x;
					settings.board_y		= rect->y - target.origin_y;
					settings.board_w		= rect->width;
					settings.board_h		= rect->height;
					settings.window_process = target.process;
					vision.watch( target.handle );
					config.update( settings );
					config.save( );
					spdlog::info( "browser {} board {} {} {}x{}", target.process, settings.board_x, settings.board_y, settings.board_w, settings.board_h );
				}
			}

			vision_t::instance( ).set_paused( false );
			renderer.set_shown( was_shown );
			insert_down = ( GetAsyncKeyState( VK_INSERT ) & 0x8000 ) != 0;
			home_down	= ( GetAsyncKeyState( VK_HOME ) & 0x8000 ) != 0;
		}

		if ( !renderer.drawing( ) )
		{
			Sleep( 16 );
			continue;
		}

		if ( actions.browse_engine )
		{
			wchar_t file[ 1024 ] { };
			const auto current = std::filesystem::path( path_text ).wstring( );

			if ( current.size( ) < std::size( file ) )
				wcscpy_s( file, current.c_str( ) );

			OPENFILENAMEW dialog { };
			dialog.lStructSize = sizeof( dialog );
			dialog.hwndOwner   = static_cast< HWND >( renderer.hwnd( ) );
			dialog.lpstrFilter = L"Programs\0*.exe\0All files\0*.*\0";
			dialog.lpstrFile   = file;
			dialog.nMaxFile	   = static_cast< DWORD >( std::size( file ) );
			dialog.Flags	   = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
			dialog.lpstrTitle  = L"Stockfish";

			if ( GetOpenFileNameW( &dialog ) != FALSE )
			{
				settings.stockfish = std::filesystem::path( file ).string( );
				std::snprintf( path_text, sizeof( path_text ), "%s", settings.stockfish.c_str( ) );
				actions.path_changed = true;
			}
		}

		if ( actions.path_changed || actions.engine_changed )
		{
			if ( actions.path_changed )
				settings.stockfish = path_text;

			config.update( settings );

			if ( !engine.start( ) )
				spdlog::error( "{}", engine.snapshot( ).status );
			else
				spdlog::info( "engine ready at {}", settings.engine );

			actions.save = true;
		}
		else if ( actions.options_changed )
		{
			config.update( settings );
			engine.set_options( );
			actions.save = true;
		}

		if ( actions.topmost_changed )
			renderer.set_topmost( settings.always_on_top );

		if ( actions.learn || actions.resync || actions.save )
			config.update( settings );

		if ( actions.learn )
			vision_t::instance( ).request_learn( );

		if ( actions.resync )
			vision_t::instance( ).request_resync( );

		if ( actions.suggest )
			vision_t::instance( ).request_suggest( );

		if ( actions.save )
			config.save( );
	}

	vision_t::instance( ).stop( );
	engine.stop( );
	arrows.destroy( );
	renderer.destroy( );
	return 0;
}
