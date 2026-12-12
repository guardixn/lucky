#include <sdk/engine/parser/parser.hxx>

#include <utils/config/config.hxx>

#if defined( _MSC_VER )
	#pragma warning( push, 0 )
#endif
#include <chess.hpp>
#if defined( _MSC_VER )
	#pragma warning( pop )
#endif

#include <charconv>
#include <utility>

static auto token_int( const std::string_view text, int& out ) -> bool
{
	const auto* begin = text.data( );
	const auto* end	  = begin + text.size( );

	auto value		  = 0;
	const auto result = std::from_chars( begin, end, value );
	if ( result.ec != std::errc( ) || result.ptr != end )
		return false;

	out = value;
	return true;
}

static auto token_u64( const std::string_view text, std::uint64_t& out ) -> bool
{
	const auto* begin = text.data( );
	const auto* end	  = begin + text.size( );

	std::uint64_t value = 0;
	const auto result	= std::from_chars( begin, end, value );
	if ( result.ec != std::errc( ) || result.ptr != end )
		return false;

	out = value;
	return true;
}

static auto split( const std::string_view line ) -> std::vector< std::string_view >
{
	std::vector< std::string_view > tokens;
	std::size_t cursor = 0;

	while ( cursor < line.size( ) )
	{
		while ( cursor < line.size( ) && line[ cursor ] == ' ' )
			++cursor;

		if ( cursor >= line.size( ) )
			break;

		const auto start = cursor;

		while ( cursor < line.size( ) && line[ cursor ] != ' ' )
			++cursor;

		tokens.emplace_back( line.substr( start, cursor - start ) );
	}

	return tokens;
}

static auto match_move( const chess::Movelist& moves, const chess::Move parsed ) -> chess::Move
{
	if ( parsed == chess::Move::NO_MOVE )
		return chess::Move::NO_MOVE;

	for ( auto index = 0; index < moves.size( ); ++index )
	{
		if ( moves[ index ] == parsed )
			return moves[ index ];
	}

	return chess::Move::NO_MOVE;
}

auto lucky::parse_line( const std::string_view line ) -> parsed_line_t
{
	parsed_line_t parsed;

	if ( line == "uciok" )
	{
		parsed.uciok = true;
		return parsed;
	}

	if ( line == "readyok" )
	{
		parsed.readyok = true;
		return parsed;
	}

	if ( line.rfind( "bestmove", 0 ) == 0 )
	{
		parsed.bestmove	  = true;
		const auto tokens = split( line );

		if ( tokens.size( ) >= 2 && tokens[ 1 ] != "none" )
			parsed.best = std::string( tokens[ 1 ] );

		if ( tokens.size( ) >= 4 && tokens[ 2 ] == "ponder" )
			parsed.ponder = std::string( tokens[ 3 ] );

		return parsed;
	}

	if ( line.rfind( "info", 0 ) != 0 )
		return parsed;

	const auto tokens = split( line );

	if ( tokens.size( ) >= 2 && tokens[ 1 ] == "string" )
		return parsed;

	parsed.info = true;
	auto reading_pv	  = false;

	for ( std::size_t index = 0; index < tokens.size( ); ++index )
	{
		const auto token = tokens[ index ];

		if ( reading_pv )
		{
			parsed.pv.emplace_back( token );
			continue;
		}

		if ( token == "lowerbound" || token == "upperbound" )
		{
			parsed.bounded = true;
			continue;
		}

		if ( index + 1 >= tokens.size( ) )
			continue;

		const auto next = tokens[ index + 1 ];

		if ( token == "depth" )
			token_int( next, parsed.depth );
		else if ( token == "multipv" )
			token_int( next, parsed.multipv );
		else if ( token == "nps" )
			token_u64( next, parsed.nps );
		else if ( token == "score" && index + 2 < tokens.size( ) )
		{
			const auto kind	 = next;
			const auto value = tokens[ index + 2 ];

			if ( kind == "cp" && token_int( value, parsed.score_cp ) )
				parsed.has_score = true;
			else if ( kind == "mate" && token_int( value, parsed.mate ) )
			{
				parsed.has_mate	 = true;
				parsed.has_score = true;
			}
		}
		else if ( token == "pv" )
			reading_pv = true;
	}

	return parsed;
}

auto lucky::to_ranked( const std::string_view fen, const parsed_line_t& line ) -> std::optional< ranked_move_t >
{
	if ( !line.has_score || line.pv.empty( ) || line.bounded || line.depth <= 0 || line.multipv < 1 || line.multipv > max_lines )
		return std::nullopt;

	chess::Board board( fen );
	ranked_move_t ranked;
	ranked.rank		= line.multipv;
	ranked.depth	= line.depth;
	ranked.score_cp = line.score_cp;
	ranked.has_mate = line.has_mate;
	ranked.mate		= line.mate;
	ranked.uci		= line.pv.front( );

	for ( std::size_t index = 0; index < line.pv.size( ); ++index )
	{
		chess::Movelist moves;
		chess::movegen::legalmoves( moves, board );
		const auto move = match_move( moves, chess::uci::uciToMove( board, line.pv[ index ] ) );

		if ( move == chess::Move::NO_MOVE )
			break;

		auto san = line.pv[ index ];
		try
		{
			san = chess::uci::moveToSan( board, move );
		}
		catch ( const std::exception& )
		{
			san = line.pv[ index ];
		}

		if ( index == 0 )
			ranked.san = san;

		if ( index == 1 )
		{
			ranked.reply  = std::string( line.pv[ index ] );
			ranked.answer = san;
		}

		if ( !ranked.line.empty( ) )
			ranked.line.push_back( ' ' );

		ranked.line += san;
		board.makeMove( move );
	}

	if ( ranked.san.empty( ) )
		return std::nullopt;

	return ranked;
}
