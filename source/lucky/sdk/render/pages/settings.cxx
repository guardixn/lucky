#include "ui.hxx"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

struct elo_preset_t
{
	const char* label = "";
	int elo			  = 0;
	bool uncapped	  = false;
};

static constexpr elo_preset_t elo_presets[] = {
	{ "Full strength", 3190, true },
	{ "3190", 3190, false },
	{ "2800", 2800, false },
	{ "2500", 2500, false },
	{ "2200", 2200, false },
	{ "1900", 1900, false },
	{ "1600", 1600, false },
	{ "1320", 1320, false },
};

struct lc0_preset_t
{
	const char* label = "";
	int elo			  = 0;
	bool uncapped	  = false;
	const char* net	  = "";
};

static constexpr lc0_preset_t lc0_presets[] = {
	{ "Full strength", 3190, true, "" },
	{ "1900", 1900, false, "maia-1900.pb.gz" },
	{ "1500", 1500, false, "maia-1500.pb.gz" },
	{ "1100", 1100, false, "maia-1100.pb.gz" },
};

static auto nnue_file( const std::filesystem::path& path ) -> bool
{
	auto extension = path.extension( ).string( );

	for ( auto& ch : extension )
	{
		if ( ch >= 'A' && ch <= 'Z' )
			ch = static_cast< char >( ch - 'A' + 'a' );
	}

	return extension == ".nnue";
}

static auto list_weight_files( ) -> std::vector< std::string >
{
	std::vector< std::string > names;
	std::error_code error;
	const auto folder = lucky::config_t::instance( ).directory( ) / "engines" / "networks";
	std::filesystem::create_directories( folder, error );

	for ( auto& entry : std::filesystem::directory_iterator( folder, error ) )
	{
		if ( error || !entry.is_regular_file( ) )
			continue;

		auto name = entry.path( ).filename( ).string( );
		auto lower = name;

		for ( auto& ch : lower )
		{
			if ( ch >= 'A' && ch <= 'Z' )
				ch = static_cast< char >( ch - 'A' + 'a' );
		}

		if ( lower.size( ) < 6 || lower.substr( lower.size( ) - 6 ) != ".pb.gz" )
			continue;

		names.push_back( name );
	}

	std::sort( names.begin( ), names.end( ) );
	return names;
}

static auto list_nets( const std::string& selected ) -> std::vector< std::string >
{
	std::vector< std::string > names;
	std::error_code error;
	const auto folder = lucky::config_t::instance( ).directory( ) / "engines" / "networks";
	std::filesystem::create_directories( folder, error );

	for ( auto& entry : std::filesystem::directory_iterator( folder, error ) )
	{
		std::error_code file_error;

		if ( error || !entry.is_regular_file( file_error ) || file_error || !nnue_file( entry.path( ) ) )
			continue;

		names.push_back( entry.path( ).filename( ).string( ) );
	}

	const auto fallback = std::string( lucky::default_net );

	if ( std::find( names.begin( ), names.end( ), fallback ) == names.end( ) )
		names.insert( names.begin( ), fallback );

	if ( !selected.empty( ) && std::find( names.begin( ), names.end( ), selected ) == names.end( ) )
		names.push_back( selected );

	std::sort( names.begin( ), names.end( ) );
	return names;
}

static auto draw_lines( lucky::view_t& view ) -> void
{
	const auto* live	 = view.live;
	const auto* status	 = live != nullptr ? live->status.c_str( ) : "stopped";
	const auto searching = live != nullptr && live->searching;
	const auto color	 = view.synced ? ImVec4( 0.45f, 0.85f, 0.5f, 1.f ) : ImVec4( 0.95f, 0.45f, 0.4f, 1.f );

	ImGui::TextColored( color, "%s", view.note.c_str( ) );
	ImGui::SameLine( );
	ImGui::Text( "| %s", status );

	if ( view.final_only )
	{
		const auto* done = lucky::shown_analysis( view );

		if ( done != nullptr )
		{
			ImGui::SameLine( );
			ImGui::Text( "| depth %d", done->depth );
		}
	}
	else if ( searching && live != nullptr )
	{
		ImGui::SameLine( );
		ImGui::Text( "| depth %d  %llu nps", live->depth, static_cast< unsigned long long >( live->nps ) );
	}

	ImGui::Text( "confidence %.2f  %s  %s", view.confidence, view.stable ? "stable" : "unstable", view.synced ? "synced" : "not synced" );

	if ( !view.fen.empty( ) )
	{
		char fen_text[ 160 ] { };
		std::snprintf( fen_text, sizeof( fen_text ), "%s", view.fen.c_str( ) );
		ImGui::SetNextItemWidth( -90.f );
		ImGui::InputText( "##fen", fen_text, sizeof( fen_text ), ImGuiInputTextFlags_ReadOnly );
		ImGui::SameLine( );

		if ( ImGui::Button( "Copy FEN" ) )
			ImGui::SetClipboardText( view.fen.c_str( ) );
	}
}

static auto draw_engine( lucky::view_t& view, lucky::actions_t& actions ) -> void
{
	auto& config = *view.config;
	std::vector< std::string > kinds { "stockfish", "lc0", "obsidian", "plentychess", "berserk", "caissa" };
	std::error_code error;
	const auto folder = lucky::config_t::instance( ).directory( ) / "engines";

	for ( auto& entry : std::filesystem::directory_iterator( folder, error ) )
	{
		if ( error || !entry.is_regular_file( ) )
			continue;

		auto name = entry.path( ).filename( ).string( );

		if ( name.size( ) < 5 )
			continue;

		auto tail = name.substr( name.size( ) - 4 );

		for ( auto& ch : tail )
		{
			if ( ch >= 'A' && ch <= 'Z' )
				ch = static_cast< char >( ch - 'A' + 'a' );
		}

		if ( tail != ".exe" )
			continue;

		auto stem = name.substr( 0, name.size( ) - 4 );

		for ( auto& ch : stem )
		{
			if ( ch >= 'A' && ch <= 'Z' )
				ch = static_cast< char >( ch - 'A' + 'a' );
		}

		auto known = false;

		for ( auto& kind_name : kinds )
		{
			if ( kind_name == stem )
				known = true;
		}

		if ( known || stem == "maia" )
			continue;

		kinds.push_back( stem );
	}

	if ( config.engine == "maia" )
		config.engine = "lc0";

	auto kind = 0;

	for ( auto index = 0; index < static_cast< int >( kinds.size( ) ); ++index )
	{
		if ( kinds[ static_cast< std::size_t >( index ) ] == config.engine )
			kind = index;
	}

	if ( ImGui::BeginCombo( "Engine##kind", kinds[ static_cast< std::size_t >( kind ) ].c_str( ) ) )
	{
		for ( auto index = 0; index < static_cast< int >( kinds.size( ) ); ++index )
		{
			const auto& name = kinds[ static_cast< std::size_t >( index ) ];

			if ( ImGui::Selectable( name.c_str( ), index == kind ) )
			{
				lucky::select_engine( config, name );
				actions.engine_changed = true;
			}
		}

		ImGui::EndCombo( );
	}

	const auto* rating = "Custom";
	const auto lc0	  = config.engine == "lc0";

	if ( lc0 )
	{
		for ( auto& preset : lc0_presets )
		{
			if ( preset.uncapped == config.uncapped && ( preset.uncapped || preset.elo == config.elo ) )
				rating = preset.label;
		}
	}
	else
	{
		for ( auto& preset : elo_presets )
		{
			if ( preset.uncapped == config.uncapped && ( preset.uncapped || preset.elo == config.elo ) )
				rating = preset.label;
		}
	}

	if ( ImGui::BeginCombo( "Rating", rating ) )
	{
		if ( lc0 )
		{
			for ( auto& preset : lc0_presets )
			{
				const auto selected = preset.uncapped == config.uncapped && ( preset.uncapped || preset.elo == config.elo );

				if ( ImGui::Selectable( preset.label, selected ) )
				{
					const auto previous = config.lc0_net;
					config.elo			= preset.elo;
					config.uncapped		= preset.uncapped;
					config.lc0_net		= preset.net;

					if ( config.lc0_net != previous )
						actions.engine_changed = true;
					else
						actions.options_changed = true;
				}
			}
		}
		else
		{
			for ( auto& preset : elo_presets )
			{
				const auto selected = preset.uncapped == config.uncapped && ( preset.uncapped || preset.elo == config.elo );

				if ( ImGui::Selectable( preset.label, selected ) )
				{
					config.elo				= preset.elo;
					config.uncapped			= preset.uncapped;
					actions.options_changed = true;
				}
			}
		}

		ImGui::EndCombo( );
	}

	ImGui::SliderInt( "Humanization", &config.humanization, 0, 100 );

	if ( ImGui::IsItemDeactivatedAfterEdit( ) )
		actions.options_changed = true;

	ImGui::SliderInt( "Search time ms", &config.movetime_ms, 50, 5000 );

	if ( ImGui::IsItemDeactivatedAfterEdit( ) )
		actions.options_changed = true;

	if ( ImGui::Checkbox( "Keep thinking", &config.keep_thinking ) )
		actions.options_changed = true;

	ImGui::SliderInt( "Depth cap", &config.depth_limit, 0, 30 );

	if ( ImGui::IsItemDeactivatedAfterEdit( ) )
		actions.options_changed = true;

	ImGui::SliderInt( "Nodes", &config.node_limit, 0, 5000000 );

	if ( ImGui::IsItemDeactivatedAfterEdit( ) )
		actions.options_changed = true;

	ImGui::SliderInt( "Move overhead ms", &config.move_overhead, 0, 300 );

	if ( ImGui::IsItemDeactivatedAfterEdit( ) )
		actions.options_changed = true;

	ImGui::SliderInt( "Lines", &config.lines, 1, lucky::max_lines );

	if ( ImGui::IsItemDeactivatedAfterEdit( ) )
		actions.options_changed = true;

	ImGui::SliderInt( "Threads", &config.threads, 1, 32 );

	if ( ImGui::IsItemDeactivatedAfterEdit( ) )
		actions.options_changed = true;

	ImGui::SliderInt( "Hash MB", &config.hash_mb, 16, 1024 );

	if ( ImGui::IsItemDeactivatedAfterEdit( ) )
		actions.options_changed = true;

	if ( config.engine == "stockfish" )
	{
		const auto selected = config.net.empty( ) ? std::string( lucky::default_net ) : config.net;
		const auto nets		= list_nets( selected );

		ImGui::TextUnformatted( "Network" );

		if ( ImGui::BeginChild( "##nets", ImVec2( 0.f, 72.f ), true ) )
		{
			for ( auto& name : nets )
			{
				if ( ImGui::Selectable( name.c_str( ), name == selected ) )
				{
					config.net				= name == lucky::default_net ? std::string { } : name;
					actions.options_changed = true;
				}
			}
		}

		ImGui::EndChild( );
	}

	if ( config.engine == "lc0" )
	{
		const auto weights = list_weight_files( );
		const auto picked  = config.lc0_net.empty( ) ? std::string( "default" ) : config.lc0_net;

		ImGui::TextUnformatted( "Network" );

		if ( ImGui::BeginChild( "##weights", ImVec2( 0.f, 72.f ), true ) )
		{
			if ( ImGui::Selectable( "default", config.lc0_net.empty( ) ) )
			{
				const auto previous = config.lc0_net;
				config.lc0_net		= { };
				lucky::sync_lc0_rating( config );

				if ( config.lc0_net != previous )
					actions.engine_changed = true;
				else
					actions.options_changed = true;
			}

			for ( auto& name : weights )
			{
				if ( ImGui::Selectable( name.c_str( ), name == picked ) )
				{
					const auto previous = config.lc0_net;
					config.lc0_net		= name;
					lucky::sync_lc0_rating( config );

					if ( config.lc0_net != previous )
						actions.engine_changed = true;
					else
						actions.options_changed = true;
				}
			}
		}

		ImGui::EndChild( );
	}
}

static auto draw_board( lucky::view_t& view, lucky::actions_t& actions ) -> void
{
	auto& config = *view.config;
	ImGui::SliderFloat( "Match confidence", &config.confidence, 0.0f, 0.5f, "%.2f" );

	if ( ImGui::IsItemDeactivatedAfterEdit( ) )
		actions.save = true;

	if ( ImGui::Checkbox( "White at the bottom", &config.white_at_bottom ) )
		actions.save = true;

	if ( ImGui::Checkbox( "White to move on resync", &config.resync_white ) )
		actions.save = true;

	if ( ImGui::Checkbox( "Auto resync", &config.auto_resync ) )
		actions.save = true;

	if ( ImGui::Button( "Place board frame" ) )
		actions.select_board = true;

	ImGui::SameLine( );

	if ( ImGui::Button( "Learn piece set" ) )
		actions.learn = true;

	ImGui::SameLine( );

	if ( ImGui::Button( "Resync" ) )
		actions.resync = true;

	ImGui::SameLine( );

	if ( ImGui::Button( "Suggest board" ) )
		actions.suggest = true;

	if ( config.has_board && !config.window_process.empty( ) )
		ImGui::Text( "%s  board %d,%d  %dx%d", config.window_process.c_str( ), config.board_x, config.board_y, config.board_w, config.board_h );
	else
		ImGui::TextUnformatted( "Board is not on a browser window." );

	ImGui::Text( "Piece set: %s", view.templates_ready ? "ready" : "not learned" );

	if ( !view.suggest.empty( ) )
		ImGui::TextWrapped( "%s", view.suggest.c_str( ) );

	if ( ImGui::Checkbox( "Opponent guess", &config.show_reply ) )
		actions.save = true;

	if ( ImGui::Checkbox( "Final result only", &config.final_only ) )
		actions.save = true;

	if ( ImGui::Checkbox( "Always on top", &config.always_on_top ) )
	{
		actions.topmost_changed = true;
		actions.save			= true;
	}

	ImGui::SliderInt( "Arrow opacity", &config.arrow_opacity, 20, 100 );

	if ( ImGui::IsItemDeactivatedAfterEdit( ) )
		actions.save = true;
}

static auto edit_color( const char* label, std::array< int, 4 >& color, lucky::actions_t& actions ) -> void
{
	float value[ 4 ] = {
		static_cast< float >( color[ 0 ] ) / 255.f,
		static_cast< float >( color[ 1 ] ) / 255.f,
		static_cast< float >( color[ 2 ] ) / 255.f,
		static_cast< float >( color[ 3 ] ) / 255.f,
	};

	if ( ImGui::ColorEdit4( label, value, ImGuiColorEditFlags_AlphaBar ) )
	{
		for ( auto index = 0; index < 4; ++index )
			color[ static_cast< std::size_t >( index ) ] = std::clamp( static_cast< int >( value[ index ] * 255.f ), 0, 255 );

		actions.save = true;
	}
}

static auto draw_colours( lucky::view_t& view, lucky::actions_t& actions ) -> void
{
	auto& config = *view.config;
	edit_color( "Best move", config.color_green, actions );
	edit_color( "Second", config.color_yellow, actions );
	edit_color( "Third", config.color_orange, actions );
	edit_color( "Reply", config.color_blue, actions );
}

auto lucky::draw_settings( view_t& view, actions_t& actions ) -> void
{
	if ( view.config == nullptr )
		return;

	if ( ImGui::BeginTabBar( "settings" ) )
	{
		if ( ImGui::BeginTabItem( "Engine" ) )
		{
			draw_engine( view, actions );
			ImGui::EndTabItem( );
		}

		if ( ImGui::BeginTabItem( "Colours" ) )
		{
			draw_colours( view, actions );
			ImGui::EndTabItem( );
		}

		if ( ImGui::BeginTabItem( "Display" ) )
		{
			draw_board( view, actions );
			ImGui::EndTabItem( );
		}

		ImGui::EndTabBar( );
	}
}

auto lucky::draw( view_t& view, actions_t& actions ) -> void
{
	const auto* viewport = ImGui::GetMainViewport( );
	ImGui::SetNextWindowPos( viewport->WorkPos );
	ImGui::SetNextWindowSize( viewport->WorkSize );

	const auto flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoSavedSettings;
	ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 8.f, 6.f ) );
	ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, ImVec2( 6.f, 3.f ) );
	ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, ImVec2( 4.f, 2.f ) );
	ImGui::Begin( "chess-luck", nullptr, flags );

	if ( ImGui::BeginTabBar( "pages" ) )
	{
		if ( ImGui::BeginTabItem( "Board" ) )
		{
			draw_lines( view );
			lucky::draw_moves( view );
			ImGui::EndTabItem( );
		}

		if ( ImGui::BeginTabItem( "Settings" ) )
		{
			draw_settings( view, actions );
			ImGui::EndTabItem( );
		}

		ImGui::EndTabBar( );
	}

	ImGui::End( );
	ImGui::PopStyleVar( 3 );
}
