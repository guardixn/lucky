#include "ui.hxx"

#include <imgui.h>

#if defined( _MSC_VER )
	#pragma warning( push, 0 )
#endif
#include <chess.hpp>
#if defined( _MSC_VER )
	#pragma warning( pop )
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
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

static auto piece_label( const char piece ) -> const char*
{
	switch ( piece )
	{
	case 'K': return "White king";
	case 'Q': return "White queen";
	case 'R': return "White rook";
	case 'B': return "White bishop";
	case 'N': return "White knight";
	case 'P': return "White pawn";
	case 'k': return "Black king";
	case 'q': return "Black queen";
	case 'r': return "Black rook";
	case 'b': return "Black bishop";
	case 'n': return "Black knight";
	case 'p': return "Black pawn";
	default: return "Empty";
	}
}

static auto diagram_column( const int square, const bool white_at_bottom ) -> int
{
	const auto file = square % 8;

	return white_at_bottom ? file : 7 - file;
}

static auto diagram_row( const int square, const bool white_at_bottom ) -> int
{
	const auto rank = square / 8;

	return white_at_bottom ? 7 - rank : rank;
}

static auto diagram_center( const ImVec2 origin, const float cell, const int square, const bool white_at_bottom ) -> ImVec2
{
	const auto column = diagram_column( square, white_at_bottom );
	const auto row	  = diagram_row( square, white_at_bottom );

	return ImVec2( origin.x + ( static_cast< float >( column ) + 0.5f ) * cell, origin.y + ( static_cast< float >( row ) + 0.5f ) * cell );
}

static auto paint_diagram_arrow( ImDrawList* list, const ImVec2 from, const ImVec2 to, const ImU32 color, const float cell ) -> void
{
	const auto dx	   = to.x - from.x;
	const auto dy	   = to.y - from.y;
	const auto length = std::sqrt( dx * dx + dy * dy );

	if ( length < 4.f )
		return;

	const auto ux	= dx / length;
	const auto uy	= dy / length;
	const auto head = std::min( cell * 0.34f, length * 0.38f );
	const auto tip	= ImVec2( to.x - ux * cell * 0.16f, to.y - uy * cell * 0.16f );
	const auto tail = ImVec2( from.x + ux * cell * 0.2f, from.y + uy * cell * 0.2f );
	const auto base = ImVec2( tip.x - ux * head, tip.y - uy * head );
	const auto px	= -uy * head * 0.42f;
	const auto py	= ux * head * 0.42f;

	list->AddLine( tail, base, color, std::max( 1.6f, cell * 0.1f ) );
	list->AddTriangleFilled( tip, ImVec2( base.x + px, base.y + py ), ImVec2( base.x - px, base.y - py ), color );
}

static auto paint_ending( ImDrawList* list, const ImVec2 origin, const float cell, const lucky::view_t& view ) -> const char*
{
	if ( !view.synced || view.fen.empty( ) )
		return nullptr;

	try
	{
		chess::Board board( view.fen );
		chess::Movelist moves;
		chess::movegen::legalmoves( moves, board );

		if ( !moves.empty( ) )
			return nullptr;

		const auto side = board.sideToMove( );

		if ( !board.pieces( chess::PieceType::KING, side ) )
			return nullptr;

		const auto king	  = board.kingSq( side ).index( );
		const auto white  = view.white_at_bottom;
		const auto mate	  = board.inCheck( );
		const auto tint	  = mate ? IM_COL32( 214, 48, 48, 120 ) : IM_COL32( 232, 186, 48, 110 );
		const auto ink	  = mate ? IM_COL32( 214, 56, 48, 240 ) : IM_COL32( 214, 164, 32, 235 );
		const auto column = diagram_column( king, white );
		const auto row	  = diagram_row( king, white );
		const auto x	  = origin.x + static_cast< float >( column ) * cell;
		const auto y	  = origin.y + static_cast< float >( row ) * cell;

		list->AddRectFilled( ImVec2( x, y ), ImVec2( x + cell, y + cell ), tint );
		list->AddRect( ImVec2( x + 1.f, y + 1.f ), ImVec2( x + cell - 1.f, y + cell - 1.f ), ink, 0.f, 0, 2.f );

		if ( mate )
		{
			auto checkers = board.checkers( );

			while ( checkers )
				paint_diagram_arrow( list, diagram_center( origin, cell, checkers.pop( ), white ), diagram_center( origin, cell, king, white ), ink, cell );

			return "Checkmate";
		}

		auto flights = chess::attacks::king( board.kingSq( side ) );

		while ( flights )
		{
			const auto square = static_cast< int >( flights.pop( ) );
			const auto piece  = board.at( chess::Square( square ) );

			if ( piece != chess::Piece::NONE && piece.color( ) == side )
				continue;

			if ( !board.isAttacked( chess::Square( square ), ~side ) )
				continue;

			auto attackers = chess::attacks::attackers( board, ~side, chess::Square( square ) );

			if ( !attackers )
				continue;

			paint_diagram_arrow( list, diagram_center( origin, cell, attackers.pop( ), white ), diagram_center( origin, cell, square, white ), ink, cell );
		}

		auto snipers = board.pieces( chess::PieceType::BISHOP, ~side ) | board.pieces( chess::PieceType::ROOK, ~side ) | board.pieces( chess::PieceType::QUEEN, ~side );

		while ( snipers )
		{
			const auto from	 = static_cast< int >( snipers.pop( ) );
			const auto type	 = board.at( chess::Square( from ) ).type( );
			const auto file	 = from % 8 - king % 8;
			const auto rank	 = from / 8 - king / 8;
			const auto line	 = file == 0 || rank == 0;
			const auto slant = file != 0 && std::abs( file ) == std::abs( rank );

			if ( type == chess::PieceType::ROOK && !line )
				continue;

			if ( type == chess::PieceType::BISHOP && !slant )
				continue;

			if ( type == chess::PieceType::QUEEN && !line && !slant )
				continue;

			const auto step_file = file == 0 ? 0 : ( file > 0 ? 1 : -1 );
			const auto step_rank = rank == 0 ? 0 : ( rank > 0 ? 1 : -1 );
			const auto steps	 = std::max( std::abs( file ), std::abs( rank ) );
			auto pinned			 = -1;
			auto blockers		 = 0;

			for ( auto step = 1; step < steps; ++step )
			{
				const auto square = king + step_rank * step * 8 + step_file * step;
				const auto piece  = board.at( chess::Square( square ) );

				if ( piece == chess::Piece::NONE )
					continue;

				++blockers;
				pinned = square;
			}

			if ( blockers != 1 )
				continue;

			const auto piece = board.at( chess::Square( pinned ) );

			if ( piece.color( ) != side || piece.type( ) == chess::PieceType::KING )
				continue;

			paint_diagram_arrow( list, diagram_center( origin, cell, from, white ), diagram_center( origin, cell, pinned, white ), ink, cell );
		}

		return "Stalemate";
	}
	catch ( const std::exception& )
	{
		return nullptr;
	}
}

static auto draw_seen( const lucky::view_t& view, const float cell ) -> const char*
{
	const auto origin = ImGui::GetCursorScreenPos( );
	auto* list		  = ImGui::GetWindowDrawList( );
	const auto light  = IM_COL32( 238, 238, 210, 255 );
	const auto dark	  = IM_COL32( 118, 150, 86, 255 );
	const auto side	  = cell * 8.f;

	ImGui::Dummy( ImVec2( side, side ) );

	for ( auto row = 0; row < 8; ++row )
	{
		for ( auto column = 0; column < 8; ++column )
		{
			const auto file	 = view.white_at_bottom ? column : 7 - column;
			const auto rank	 = view.white_at_bottom ? 7 - row : row;
			const auto index = rank * 8 + file;
			const auto piece = view.squares[ static_cast< std::size_t >( index ) ];
			const auto gap	 = view.gaps[ static_cast< std::size_t >( index ) ];
			const auto x	 = origin.x + static_cast< float >( column ) * cell;
			const auto y	 = origin.y + static_cast< float >( row ) * cell;
			const auto color = ( file + rank ) % 2 == 0 ? dark : light;

			list->AddRectFilled( ImVec2( x, y ), ImVec2( x + cell, y + cell ), color );

			if ( piece != '.' && piece != '\0' )
			{
				const auto white_piece = piece >= 'A' && piece <= 'Z';
				char glyph[ 2 ] { piece, '\0' };
				const auto size	  = ImGui::CalcTextSize( glyph );
				const auto center = ImVec2( x + cell * 0.5f, y + cell * 0.5f );
				list->AddCircleFilled( center, cell * 0.34f, white_piece ? IM_COL32( 248, 246, 240, 255 ) : IM_COL32( 28, 26, 24, 255 ) );
				const auto ink = white_piece ? IM_COL32( 24, 22, 20, 255 ) : IM_COL32( 248, 246, 240, 255 );
				list->AddText( ImVec2( center.x - size.x * 0.5f, center.y - size.y * 0.5f ), ink, glyph );
			}

			if ( gap > 0.f && gap < 0.55f )
				list->AddRect( ImVec2( x + 1.f, y + 1.f ), ImVec2( x + cell - 1.f, y + cell - 1.f ), IM_COL32( 210, 64, 48, 220 ) );

			ImGui::SetCursorScreenPos( ImVec2( x, y ) );
			ImGui::PushID( index );
			ImGui::InvisibleButton( "square", ImVec2( cell, cell ) );

			if ( ImGui::IsItemHovered( ) )
			{
				char tip[ 64 ] { };
				std::snprintf( tip, sizeof( tip ), "%s\n%.0f%%", piece_label( piece ), static_cast< double >( gap ) * 100.0 );
				ImGui::SetTooltip( "%s", tip );
			}

			ImGui::PopID( );
		}
	}

	const auto ending = paint_ending( list, origin, cell, view );
	ImGui::SetCursorScreenPos( ImVec2( origin.x + side, origin.y ) );
	return ending;
}

static auto paint_eval_bar( const float ours, const bool you_white, const float height ) -> void
{
	const auto width = 14.f;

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

	const auto you_white = view.white_at_bottom;

	const auto cp		 = ready ? white_cp( *analysis ) : 0;
	const auto mate		 = ready && white_mate( *analysis );
	const auto white_win = ready ? win_rate( cp, mate ) : 0.5f;

	const auto ours = you_white ? white_win : 1.f - white_win;

	const auto your_turn = ready && analysis->white_to_move == you_white;
	const auto your_cp	 = you_white ? cp : -cp;
	const auto your_mate = mate;

	const auto cell	 = 28.f;
	const auto board = cell * 8.f;
	const auto row	 = ImGui::GetCursorScreenPos( );

	paint_eval_bar( ready ? ours : 0.5f, you_white, board );
	ImGui::SetCursorScreenPos( ImVec2( row.x + 18.f, row.y ) );
	const auto ending = draw_seen( view, cell );
	ImGui::SetCursorScreenPos( ImVec2( row.x + 18.f + board + 8.f, row.y ) );
	ImGui::BeginGroup( );

	const auto asked = view.config != nullptr ? std::clamp( view.config->lines, 1, max_lines ) : max_lines;
	const auto count = ready ? std::min( asked, std::min( analysis->line_count, static_cast< int >( analysis->moves.size( ) ) ) ) : 0;

	ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 0.62f, 0.62f, 0.58f, 1.f ) );
	ImGui::BeginChild( "lines", ImVec2( 230.f, 80.f ), false );

	for ( auto index = 0; index < count; ++index )
	{
		const auto& line = analysis->moves[ static_cast< std::size_t >( index ) ].line;

		if ( !line.empty( ) )
			ImGui::TextWrapped( "%s", line.c_str( ) );
	}

	ImGui::EndChild( );
	ImGui::PopStyleColor( );

	if ( ending != nullptr )
		ImGui::TextUnformatted( ending );
	else if ( !ready )
		ImGui::TextUnformatted( you_white ? "White. No lines yet." : "Black. No lines yet." );
	else
	{
		const auto& best  = analysis->moves.front( );
		const auto played = your_turn ? best.san : std::string { };
		const auto eval	  = format_eval( best, your_turn );
		char caption[ 80 ] { };

		if ( your_turn )
			std::snprintf( caption, sizeof( caption ), "%s  %s  d%d", played.empty( ) ? "-" : played.c_str( ), eval.c_str( ), best.depth );
		else
			std::snprintf( caption, sizeof( caption ), "Their turn  %s", eval.c_str( ) );

		ImGui::TextUnformatted( caption );
		ImGui::TextUnformatted( describe( your_cp, your_mate ) );

		const auto flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp;
		static constexpr ImU32 tints[] = {
			IM_COL32( 78, 214, 96, 70 ),
			IM_COL32( 232, 198, 64, 60 ),
			IM_COL32( 232, 142, 52, 55 ),
		};

		if ( ImGui::BeginTable( "moves", 3, flags, ImVec2( 220.f, std::max( 72.f, board - 124.f ) ) ) )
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

				if ( !your_turn || move.san.empty( ) )
					ImGui::TextUnformatted( "-" );
				else
					ImGui::TextUnformatted( move.san.c_str( ) );

				ImGui::TableNextColumn( );
				const auto eval_row = format_eval( move, your_turn );
				ImGui::TextUnformatted( eval_row.c_str( ) );
			}

			ImGui::EndTable( );
		}
	}

	ImGui::EndGroup( );
	ImGui::SetCursorScreenPos( ImVec2( row.x, row.y + board + 8.f ) );
	ImGui::BeginChild( "played", ImVec2( 0.f, 64.f ), false );

	if ( view.played.empty( ) )
		ImGui::TextUnformatted( "No moves yet." );
	else
	{
		std::string sheet;
		auto number = 1;

		for ( auto index = 0; index < static_cast< int >( view.played.size( ) ); ++index )
		{
			if ( index % 2 == 0 )
			{
				if ( !sheet.empty( ) )
					sheet += "  ";

				sheet += std::to_string( number );
				sheet += ". ";
				++number;
			}
			else
				sheet += " ";

			sheet += view.played[ static_cast< std::size_t >( index ) ];
		}

		ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 0.84f, 0.84f, 0.8f, 1.f ) );
		ImGui::TextWrapped( "%s", sheet.c_str( ) );
		ImGui::PopStyleColor( );
	}

	ImGui::EndChild( );
}
