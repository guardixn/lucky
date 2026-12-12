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

static auto list_nets( const std::string& selected ) -> std::vector< std::string >
{
	std::vector< std::string > names;
	std::error_code error;
	const auto folder = lucky::config_t::instance( ).directory( ) / "nnue";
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
	auto& config		= *view.config;
	const char* kinds[] = { "Stockfish", "Lc0", "Maia" };
	auto kind			= 0;

	if ( config.engine == "lc0" )
		kind = 1;
	else if ( config.engine == "maia" )
		kind = 2;

	if ( ImGui::BeginCombo( "Engine##kind", kinds[ kind ] ) )
	{
		for ( auto index = 0; index < 3; ++index )
		{
			if ( ImGui::Selectable( kinds[ index ], index == kind ) )
			{
				config.engine			= index == 1 ? "lc0" : index == 2 ? "maia" : "stockfish";
				actions.engine_changed	= true;
			}
		}

		ImGui::EndCombo( );
	}

	if ( config.engine == "lc0" )
		ImGui::TextUnformatted( "engines/lc0.exe" );
	else if ( config.engine == "maia" )
		ImGui::TextUnformatted( "engines/maia.exe" );

	const auto* rating = "Custom";

	for ( auto& preset : elo_presets )
	{
		if ( preset.uncapped == config.uncapped && ( preset.uncapped || preset.elo == config.elo ) )
			rating = preset.label;
	}

	if ( ImGui::BeginCombo( "Rating", rating ) )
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

		ImGui::EndCombo( );
	}

	ImGui::BeginDisabled( config.uncapped );
	ImGui::SliderInt( "Strength", &config.elo, 1320, 3190 );

	if ( ImGui::IsItemDeactivatedAfterEdit( ) )
		actions.options_changed = true;

	ImGui::EndDisabled( );

	if ( ImGui::Checkbox( "Full strength", &config.uncapped ) )
		actions.options_changed = true;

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

	ImGui::SliderInt( "Move overhead ms", &config.move_overhead, 0, 300 );

	if ( ImGui::IsItemDeactivatedAfterEdit( ) )
		actions.options_changed = true;

	ImGui::SliderInt( "Lines", &config.lines, 1, 4 );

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

	if ( config.engine == "stockfish" && view.engine_path != nullptr )
	{
		ImGui::InputText( "Path", view.engine_path, static_cast< std::size_t >( view.engine_path_size ) );

		if ( ImGui::IsItemDeactivatedAfterEdit( ) )
			actions.path_changed = true;
	}

	if ( ImGui::Button( "Browse engine" ) )
		actions.browse_engine = true;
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
}

static auto draw_overlay( lucky::view_t& view, lucky::actions_t& actions ) -> void
{
	auto& config = *view.config;

	if ( ImGui::Checkbox( "Show reply", &config.show_reply ) )
		actions.save = true;

	if ( ImGui::Checkbox( "Final result only", &config.final_only ) )
		actions.save = true;

	if ( ImGui::Checkbox( "Always on top", &config.always_on_top ) )
	{
		actions.topmost_changed = true;
		actions.save			= true;
	}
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

		if ( ImGui::BeginTabItem( "Board" ) )
		{
			draw_board( view, actions );
			ImGui::EndTabItem( );
		}

		if ( ImGui::BeginTabItem( "Overlay" ) )
		{
			draw_overlay( view, actions );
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
