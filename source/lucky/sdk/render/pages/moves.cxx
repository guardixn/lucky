#include "ui.hxx"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

static auto format_eval( const lucky::ranked_move_t& move, const bool white_to_move ) -> std::string
{
	const auto sign = white_to_move ? 1 : -1;
	char text[ 32 ] { };

	if ( move.has_mate )
	{
		const auto mate = sign * move.mate;

		std::snprintf( text, sizeof( text ), "%sM%d", mate > 0 ? "+" : "-", mate > 0 ? mate : -mate );
		return text;
	}

	const auto centipawns = sign * move.score_cp;
	const auto pawns	  = centipawns / 100;
	const auto fraction	  = centipawns >= 0 ? centipawns % 100 : -( centipawns % 100 );

	std::snprintf( text, sizeof( text ), "%s%d.%02d", centipawns > 0 ? "+" : ( centipawns < 0 ? "-" : "" ), pawns >= 0 ? pawns : -pawns, fraction );
	return text;
}

static auto white_cp( const lucky::analysis_t& analysis ) -> int
{
	if ( analysis.moves.empty( ) )
		return 0;

	const auto& move = analysis.moves.front( );
	const auto sign	 = analysis.white_to_move ? 1 : -1;
	return sign * ( move.has_mate ? move.mate * 10000 : move.score_cp );
}

static auto white_mate( const lucky::analysis_t& analysis ) -> bool
{
	return !analysis.moves.empty( ) && analysis.moves.front( ).has_mate;
}

static auto win_rate( const int cp, const bool mate ) -> float
{
	if ( mate )
		return cp > 0 ? 1.f : 0.f;

	const auto capped = static_cast< float >( std::clamp( cp, -1000, 1000 ) );
	return 1.f / ( 1.f + std::exp( -0.00368208f * capped ) );
}

static auto describe( const int cp, const bool mate ) -> const char*
{
	if ( mate )
		return cp > 0 ? "You have a forced mate" : "Opponent has a forced mate";

	const auto magnitude = cp >= 0 ? cp : -cp;

	if ( magnitude < 20 )
		return "Equal";

	if ( magnitude < 80 )
		return cp > 0 ? "Slightly better for you" : "Slightly better for them";

	if ( magnitude < 200 )
		return cp > 0 ? "Better for you" : "Better for them";

	return cp > 0 ? "The line is ahead for you" : "The line is ahead for them";
}

static auto paint_eval_bar( const float ours, const bool you_white ) -> void
{
	const auto width  = 18.f;
	const auto height = 168.f;

	const auto origin = ImGui::GetCursorScreenPos( );
	auto* list		  = ImGui::GetWindowDrawList( );

	const auto white = IM_COL32( 236, 236, 228, 255 );
	const auto black = IM_COL32( 38, 36, 33, 255 );
	const auto span	 = height * std::clamp( ours, 0.f, 1.f );

	const ImVec2 corner( origin.x + width, origin.y + height );

	const auto you	= you_white ? white : black;
	const auto them = you_white ? black : white;

	list->AddRectFilled( origin, corner, them );
	list->AddRectFilled( ImVec2( origin.x, origin.y + height - span ), corner, you );
	list->AddRect( origin, corner, IM_COL32( 90, 86, 80, 255 ) );

	ImGui::Dummy( ImVec2( width, height ) );
}

auto lucky::draw_moves( const view_t& view ) -> void
{
	const auto* analysis = shown_analysis( view );
	const auto ready	 = analysis != nullptr && analysis->line_count > 0 && !analysis->moves.empty( );

	const auto you_white = view.config == nullptr || view.config->white_at_bottom;

	const auto cp		 = ready ? white_cp( *analysis ) : 0;
	const auto mate		 = ready && white_mate( *analysis );
	const auto white_win = ready ? win_rate( cp, mate ) : 0.5f;

	const auto ours = you_white ? white_win : 1.f - white_win;

	const auto your_turn = ready && analysis->white_to_move == you_white;
	const auto your_cp	 = you_white ? cp : -cp;
	const auto your_mate = mate;

	if ( !ready )
	{
		paint_eval_bar( 0.5f, you_white );

		ImGui::SameLine( );
		ImGui::TextUnformatted( you_white ? "You are White. No lines yet." : "You are Black. No lines yet." );

		return;
	}

	const auto& best   = analysis->moves.front( );
	const auto& played = your_turn ? best.san : best.answer;
	const auto eval	   = format_eval( best, your_turn );
	char caption[ 64 ] { };

	if ( your_turn )
		std::snprintf( caption, sizeof( caption ), "Your move, depth %d", best.depth );
	else if ( played.empty( ) )
		std::snprintf( caption, sizeof( caption ), "Their turn" );
	else
		std::snprintf( caption, sizeof( caption ), "Your answer, depth %d", best.depth );

	ImGui::SetWindowFontScale( 1.35f );

	if ( !played.empty( ) )
		ImGui::TextColored( ImVec4( 0.45f, 0.86f, 0.48f, 1.f ), "%s", played.c_str( ) );
	else
		ImGui::TextUnformatted( "..." );

	ImGui::SameLine( );

	ImGui::TextUnformatted( eval.c_str( ) );
	ImGui::SetWindowFontScale( 1.f );
	ImGui::TextUnformatted( caption );
	ImGui::TextUnformatted( describe( your_cp, your_mate ) );

	paint_eval_bar( ours, you_white );

	ImGui::SameLine( );

	const auto flags			   = ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp;
	const auto count			   = std::min( 4, std::min( analysis->line_count, static_cast< int >( analysis->moves.size( ) ) ) );
	static constexpr ImU32 tints[] = {
		IM_COL32( 78, 214, 96, 70 ),
		IM_COL32( 232, 198, 64, 60 ),
		IM_COL32( 232, 142, 52, 55 ),
	};

	if ( ImGui::BeginTable( "moves", 3, flags, ImVec2( 0.f, 168.f ) ) )
	{
		ImGui::TableSetupColumn( "#", ImGuiTableColumnFlags_WidthFixed, 36.f );
		ImGui::TableSetupColumn( "Move", ImGuiTableColumnFlags_WidthFixed, 88.f );
		ImGui::TableSetupColumn( "Eval", ImGuiTableColumnFlags_WidthFixed, 72.f );
		ImGui::TableHeadersRow( );

		for ( auto index = 0; index < count; ++index )
		{
			const auto& move = analysis->moves[ static_cast< std::size_t >( index ) ];
			ImGui::TableNextRow( );

			ImGui::TableSetBgColor( ImGuiTableBgTarget_RowBg0, index < 3 ? tints[ index ] : IM_COL32( 255, 255, 255, 16 ) );

			ImGui::TableNextColumn( );
			ImGui::Text( "%d/%d", index + 1, move.depth );
			ImGui::TableNextColumn( );

			const auto& cell = your_turn ? move.san : move.answer;

			if ( cell.empty( ) )
				ImGui::TextUnformatted( "-" );
			else
				ImGui::TextUnformatted( cell.c_str( ) );
			ImGui::TableNextColumn( );

			const auto row = format_eval( move, your_turn );
			ImGui::TextUnformatted( row.c_str( ) );
		}

		ImGui::EndTable( );
	}

	if ( !best.line.empty( ) )
	{
		ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 0.78f, 0.78f, 0.74f, 1.f ) );
		ImGui::TextWrapped( "%s", best.line.c_str( ) );
		ImGui::PopStyleColor( );
	}
}
