#include "tracker.hxx"

#if defined( _MSC_VER )
	#pragma warning( push, 0 )
#endif
#include <chess.hpp>
#if defined( _MSC_VER )
	#pragma warning( pop )
#endif

#include <spdlog/spdlog.h>

#include <algorithm>
#include <exception>
#include <string_view>

static constexpr std::string_view start_fen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

struct step_t
{
	int distance = 64;
	int rivals	 = 0;

	std::string fen;

	chess::Move first  = chess::Move::NO_MOVE;
	chess::Move second = chess::Move::NO_MOVE;

	bool pair = false;
};

struct castle_t
{
	int king_from;
	int king_to;

	int rook_from;
	int rook_to;

	char king;
	char rook;

	const char* uci;
};

static auto piece_char( const chess::Piece piece ) -> char
{
	const auto text = static_cast< std::string >( piece );
	return text.empty( ) ? '.' : text[ 0 ];
}

static auto squares_of( const chess::Board& board ) -> std::array< char, 64 >
{
	std::array< char, 64 > squares { };

	for ( auto index = 0; index < 64; ++index )
		squares[ index ] = piece_char( board.at( chess::Square( index ) ) );

	return squares;
}

static auto fen_from_squares( const std::array< char, 64 >& squares, const bool white_to_move ) -> std::string
{
	std::string placement;

	for ( auto rank = 7; rank >= 0; --rank )
	{
		auto empty = 0;

		for ( auto file = 0; file < 8; ++file )
		{
			const auto piece = squares[ rank * 8 + file ];

			if ( piece == '.' || piece == '\0' )
			{
				++empty;
				continue;
			}

			if ( empty > 0 )
			{
				placement.push_back( static_cast< char >( '0' + empty ) );
				empty = 0;
			}

			placement.push_back( piece );
		}

		if ( empty > 0 )
			placement.push_back( static_cast< char >( '0' + empty ) );

		if ( rank > 0 )
			placement.push_back( '/' );
	}

	auto fen = placement;
	fen += white_to_move ? " w " : " b ";
	fen += "- - 0 1";
	return fen;
}

static auto stockfish_ok( const std::array< char, 64 >& squares ) -> bool
{
	int pawns[ 2 ] { };
	int knights[ 2 ] { };
	int bishops[ 2 ] { };
	int rooks[ 2 ] { };
	int queens[ 2 ] { };

	for ( auto index = 0; index < 64; ++index )
	{
		const auto piece = squares[ static_cast< std::size_t >( index ) ];
		if ( piece == '.' || piece == '\0' )
			continue;

		const auto upper = piece >= 'A' && piece <= 'Z';
		const auto lower = piece >= 'a' && piece <= 'z';
		if ( !upper && !lower )
			return false;

		const auto side = upper ? 0 : 1;
		const auto kind = upper ? piece : static_cast< char >( piece - 'a' + 'A' );
		const auto rank = index >> 3;
		if ( kind == 'P' )
		{
			if ( rank == 0 || rank == 7 )
				return false;

			++pawns[ side ];
		}
		else if ( kind == 'N' )
			++knights[ side ];
		else if ( kind == 'B' )
			++bishops[ side ];
		else if ( kind == 'R' )
			++rooks[ side ];
		else if ( kind == 'Q' )
			++queens[ side ];
		else if ( kind != 'K' )
			return false;
	}

	for ( auto side = 0; side < 2; ++side )
	{
		if ( pawns[ side ] > 8 )
			return false;

		const auto extra = std::max( knights[ side ] - 2, 0 ) + std::max( bishops[ side ] - 2, 0 ) + std::max( rooks[ side ] - 2, 0 ) + std::max( queens[ side ] - 1, 0 );
		if ( extra > 8 - pawns[ side ] )
			return false;
	}

	return true;
}

static auto slot_of( const char piece ) -> int
{
	static constexpr char order[] = "PNBRQKpnbrqk";

	const auto* end	  = order + 12;
	const auto* found = std::find( order, end, piece );

	return found == end ? -1 : static_cast< int >( found - order );
}

static auto conserved( const std::array< char, 64 >& before, const std::array< char, 64 >& after ) -> bool
{
	int depart[ 12 ] { };
	int arrive[ 12 ] { };

	for ( auto index = 0; index < 64; ++index )
	{
		const auto was = before[ static_cast< std::size_t >( index ) ];
		const auto now = after[ static_cast< std::size_t >( index ) ];
		if ( was == now )
			continue;

		const auto from = slot_of( was );
		const auto to	= slot_of( now );
		if ( from >= 0 )
			++depart[ from ];

		if ( to >= 0 )
			++arrive[ to ];
	}

	auto moved = 0, dropped = 0, created = 0;

	int drop_slot[ 2 ] { };
	auto create_slot = -1;

	for ( auto slot = 0; slot < 12; ++slot )
	{
		if ( depart[ slot ] == arrive[ slot ] )
		{
			if ( depart[ slot ] > 0 )
				++moved;

			continue;
		}

		if ( depart[ slot ] == arrive[ slot ] + 1 && dropped < 2 )
		{
			drop_slot[ dropped ] = slot;
			++dropped;
			continue;
		}

		if ( arrive[ slot ] == depart[ slot ] + 1 && created == 0 )
		{
			create_slot = slot;
			++created;
			continue;
		}

		return false;
	}

	if ( created == 0 && dropped == 0 && moved > 0 )
		return true;

	if ( created == 0 && dropped == 1 && moved > 0 )
		return true;

	if ( created != 1 || moved != 0 || ( dropped != 1 && dropped != 2 ) )
		return false;

	const auto white = create_slot < 6;
	auto pawn		 = false;

	for ( auto index = 0; index < dropped; ++index )
	{
		if ( white && drop_slot[ index ] == 0 )
			pawn = true;

		if ( !white && drop_slot[ index ] == 6 )
			pawn = true;
	}

	const auto piece = white ? create_slot >= 1 && create_slot <= 4 : create_slot >= 7 && create_slot <= 10;
	return pawn && piece;
}

static auto king_count( const std::array< char, 64 >& squares, const char king ) -> int
{
	auto count = 0;

	for ( const auto piece : squares )
	{
		if ( piece == king )
			++count;
	}

	return count;
}

static auto castle_uci( const std::array< char, 64 >& before, const std::array< char, 64 >& after ) -> std::string
{
	static constexpr castle_t table[] = {
		{ 4, 7, 6, 5, 'K', 'R', "e1g1" },
		{ 4, 0, 2, 3, 'K', 'R', "e1c1" },
		{ 60, 63, 62, 61, 'k', 'r', "e8g8" },
		{ 60, 56, 58, 59, 'k', 'r', "e8c8" },
	};

	for ( const auto& item : table )
	{
		if ( before[ static_cast< std::size_t >( item.king_from ) ] != item.king || before[ static_cast< std::size_t >( item.rook_from ) ] != item.rook )
			continue;

		if ( after[ static_cast< std::size_t >( item.king_to ) ] != item.king || after[ static_cast< std::size_t >( item.rook_to ) ] != item.rook )
			continue;

		const auto left = after[ static_cast< std::size_t >( item.king_from ) ];
		const auto home = after[ static_cast< std::size_t >( item.rook_from ) ];
		if ( ( left != '.' && left != '\0' ) || ( home != '.' && home != '\0' ) )
			continue;

		auto rest = true;

		for ( auto index = 0; index < 64; ++index )
		{
			if ( index == item.king_from || index == item.rook_from || index == item.king_to || index == item.rook_to )
				continue;

			if ( before[ static_cast< std::size_t >( index ) ] != after[ static_cast< std::size_t >( index ) ] )
				rest = false;
		}

		if ( rest )
			return item.uci;
	}

	return { };
}

static auto promo_uci( const std::array< char, 64 >& before, const std::array< char, 64 >& after ) -> std::string
{
	int diff[ 2 ] { };
	auto count = 0;

	for ( auto index = 0; index < 64; ++index )
	{
		if ( before[ static_cast< std::size_t >( index ) ] == after[ static_cast< std::size_t >( index ) ] )
			continue;

		if ( count == 2 )
			return { };

		diff[ count ] = index;
		++count;
	}

	if ( count != 2 )
		return { };

	auto from = -1;

	if ( before[ static_cast< std::size_t >( diff[ 0 ] ) ] == 'P' || before[ static_cast< std::size_t >( diff[ 0 ] ) ] == 'p' )
		from = diff[ 0 ];

	if ( before[ static_cast< std::size_t >( diff[ 1 ] ) ] == 'P' || before[ static_cast< std::size_t >( diff[ 1 ] ) ] == 'p' )
	{
		if ( from >= 0 )
			return { };

		from = diff[ 1 ];
	}

	if ( from < 0 )
		return { };

	const auto to	= diff[ 0 ] == from ? diff[ 1 ] : diff[ 0 ];
	const auto pawn = before[ static_cast< std::size_t >( from ) ];
	const auto born = after[ static_cast< std::size_t >( to ) ];
	const auto left = after[ static_cast< std::size_t >( from ) ];
	if ( left != '.' && left != '\0' )
		return { };

	const auto rank = to >> 3;
	char promo		= 0;

	if ( pawn == 'P' && rank == 7 && ( born == 'Q' || born == 'R' || born == 'B' || born == 'N' ) )
		promo = static_cast< char >( born - 'A' + 'a' );
	else if ( pawn == 'p' && rank == 0 && ( born == 'q' || born == 'r' || born == 'b' || born == 'n' ) )
		promo = born;

	if ( promo == 0 )
		return { };

	std::string uci;
	uci.push_back( static_cast< char >( 'a' + ( from & 7 ) ) );
	uci.push_back( static_cast< char >( '1' + ( from >> 3 ) ) );
	uci.push_back( static_cast< char >( 'a' + ( to & 7 ) ) );
	uci.push_back( static_cast< char >( '1' + rank ) );
	uci.push_back( promo );
	return uci;
}

auto lucky::tracker_t::at_start( const std::array< char, 64 >& squares ) const -> bool
{
	return squares == squares_of( chess::Board( std::string( start_fen ) ) );
}

auto lucky::tracker_t::remember( ) -> void
{
	if ( past_count == static_cast< int >( past.size( ) ) )
	{
		for ( auto index = 1; index < past_count; ++index )
			past[ static_cast< std::size_t >( index - 1 ) ] = past[ static_cast< std::size_t >( index ) ];

		--past_count;
	}

	past[ static_cast< std::size_t >( past_count ) ].fen	 = fen;
	past[ static_cast< std::size_t >( past_count ) ].squares = current;

	++past_count;
}

auto lucky::tracker_t::restore( const std::array< char, 64 >& squares ) -> bool
{
	auto found = -1;
	std::string seen;

	for ( auto index = past_count - 1; index >= 0; --index )
	{
		if ( past[ static_cast< std::size_t >( index ) ].squares != squares )
			continue;

		const auto& stored = past[ static_cast< std::size_t >( index ) ].fen;
		if ( found >= 0 && stored != seen )
			return false;

		if ( found < 0 )
		{
			found = index;
			seen  = stored;
		}
	}

	if ( found < 0 )
		return false;

	fen		   = past[ static_cast< std::size_t >( found ) ].fen;
	current	   = past[ static_cast< std::size_t >( found ) ].squares;
	past_count = found;
	note	   = "synced";
	return true;
}

auto lucky::tracker_t::in_past( const std::array< char, 64 >& squares ) const -> bool
{
	for ( auto index = 0; index < past_count; ++index )
	{
		if ( past[ static_cast< std::size_t >( index ) ].squares == squares )
			return true;
	}

	return false;
}

auto lucky::tracker_t::cooling( ) const -> bool
{
	return std::chrono::steady_clock::now( ) - moved_at < std::chrono::milliseconds( 3000 );
}

static auto hamming( const std::array< char, 64 >& left, const std::array< char, 64 >& right ) -> int
{
	auto count = 0;

	for ( auto index = 0; index < 64; ++index )
	{
		if ( left[ static_cast< std::size_t >( index ) ] != right[ static_cast< std::size_t >( index ) ] )
			++count;
	}

	return count;
}

static auto consider( step_t& best, const int distance, const chess::Board& board, const chess::Move first, const chess::Move second, const bool pair ) -> void
{
	if ( distance > 2 )
		return;

	const auto placed = board.getFen( false );

	if ( distance < best.distance )
	{
		best.distance = distance;
		best.rivals	  = 1;
		best.fen	  = placed;
		best.first	  = first;
		best.second	  = second;
		best.pair	  = pair;
		return;
	}

	if ( distance == best.distance && placed != best.fen )
		++best.rivals;
}

auto lucky::tracker_t::follow( const std::array< char, 64 >& squares ) -> bool
{
	const auto stay = hamming( squares, current );
	if ( ( stay < 2 || stay > 12 ) || !conserved( current, squares ) )
		return false;

	chess::Board board( fen );

	auto accept = [ & ]( const std::string& uci ) -> bool {
		if ( uci.empty( ) )
			return false;

		const auto move = chess::uci::uciToMove( board, uci );
		if ( move == chess::Move::NO_MOVE || !board.isLegal( move ) )
			return false;

		have_skip = false;
		held_set  = false;
		moved_at  = std::chrono::steady_clock::now( );

		remember( );
		auto label = uci;

		try
		{
			label = chess::uci::moveToSan( board, move );
		}
		catch ( const std::exception& )
		{
			label = uci;
		}

		played.push_back( label );

		if ( played.size( ) > 160 )
			played.erase( played.begin( ) );

		board.makeMove( move );

		spdlog::info( "move {}", uci );

		fen		= board.getFen( );
		current = squares_of( board );
		note	= "synced";
		return true;
	};

	if ( accept( castle_uci( current, squares ) ) || accept( promo_uci( current, squares ) ) )
		return true;

	chess::Movelist moves;
	chess::movegen::legalmoves( moves, board );

	step_t best;

	for ( auto index = 0; index < moves.size( ); ++index )
	{
		auto next = board;
		next.makeMove( moves[ index ] );
		consider( best, hamming( squares_of( next ), squares ), next, moves[ index ], chess::Move::NO_MOVE, false );
	}

	if ( best.distance != 0 && stay >= 4 )
	{
		step_t pair;

		for ( auto index = 0; index < moves.size( ); ++index )
		{
			auto after = board;
			after.makeMove( moves[ index ] );

			chess::Movelist replies;
			chess::movegen::legalmoves( replies, after );

			for ( auto reply = 0; reply < replies.size( ); ++reply )
			{
				auto done = after;
				done.makeMove( replies[ reply ] );
				consider( pair, hamming( squares_of( done ), squares ), done, moves[ index ], replies[ reply ], true );
			}
		}

		if ( pair.rivals == 1 && pair.distance == 0 && pair.pair )
			best = pair;
	}

	if ( best.rivals != 1 || best.distance + 2 > stay )
		return false;

	have_skip = false;
	held_set  = false;
	moved_at  = std::chrono::steady_clock::now( );

	remember( );
	auto first_label = chess::uci::moveToUci( best.first );

	try
	{
		first_label = chess::uci::moveToSan( board, best.first );
	}
	catch ( const std::exception& )
	{
	}

	played.push_back( first_label );
	board.makeMove( best.first );

	if ( best.pair )
	{
		fen		= board.getFen( );
		current = squares_of( board );
		auto second_label = chess::uci::moveToUci( best.second );

		try
		{
			second_label = chess::uci::moveToSan( board, best.second );
		}
		catch ( const std::exception& )
		{
		}

		played.push_back( second_label );
		remember( );
		board.makeMove( best.second );

		spdlog::info( "move {} {}", chess::uci::moveToUci( best.first ), chess::uci::moveToUci( best.second ) );
	}
	else
		spdlog::info( "move {}", chess::uci::moveToUci( best.first ) );

	if ( played.size( ) > 160 )
		played.erase( played.begin( ), played.end( ) - 160 );

	fen		= board.getFen( );
	current = squares_of( board );
	note	= "synced";
	return true;
}

auto lucky::tracker_t::reset_start( ) -> void
{
	fen			 = std::string( start_fen );
	sync		 = sync_state::synced;
	note		 = "start position";
	current		 = squares_of( chess::Board( fen ) );
	past_count	 = 0;
	held_set	 = false;
	held_repeats = 0;
	held_changed = 0;
	have_skip	 = false;
	played.clear( );
}

auto lucky::tracker_t::resync( const std::array< char, 64 >& squares, const bool white_to_move ) -> bool
{
	if ( !turn_ok( squares, white_to_move ) )
	{
		sync = sync_state::unsynced;
		note = king_count( squares, 'K' ) != 1 || king_count( squares, 'k' ) != 1 ? "need both kings" : "invalid position";
		return false;
	}

	chess::Board board;
	if ( !board.setFen( fen_from_squares( squares, white_to_move ) ) )
	{
		sync = sync_state::unsynced;
		note = "invalid position";
		return false;
	}

	fen			 = board.getFen( );
	current		 = squares_of( board );
	sync		 = sync_state::synced;
	note		 = "resynced";
	past_count	 = 0;
	held_set	 = false;
	held_repeats = 0;
	held_changed = 0;
	have_skip	 = false;
	played.clear( );
	return true;
}

static auto side_playable( const std::array< char, 64 >& squares, const bool white ) -> bool
{
	if ( !stockfish_ok( squares ) || king_count( squares, 'K' ) != 1 || king_count( squares, 'k' ) != 1 )
		return false;

	chess::Board board;
	if ( !board.setFen( fen_from_squares( squares, white ) ) )
		return false;

	const auto opponent = ~board.sideToMove( );
	return !board.isAttacked( board.kingSq( opponent ), board.sideToMove( ) );
}

auto lucky::tracker_t::playable( const std::array< char, 64 >& squares ) const -> bool
{
	return side_playable( squares, true ) || side_playable( squares, false );
}

auto lucky::tracker_t::turn_ok( const std::array< char, 64 >& squares, const bool white_to_move ) const -> bool
{
	return side_playable( squares, white_to_move );
}

auto lucky::tracker_t::grid_ok( const std::array< char, 64 >& squares ) const -> bool
{
	if ( king_count( squares, 'K' ) != 1 || king_count( squares, 'k' ) != 1 )
		return false;

	return stockfish_ok( squares );
}

auto lucky::tracker_t::adopt( const std::array< char, 64 >& squares, const bool prefer_white ) -> bool
{
	const auto playable = [ & ]( const bool white ) -> bool {
		return side_playable( squares, white );
	};

	auto side = prefer_white;

	if ( !playable( side ) )
	{
		side = !side;

		if ( !playable( side ) )
			return false;
	}

	return resync( squares, side );
}

auto lucky::tracker_t::observe( const std::array< char, 64 >& squares ) -> bool
{
	try
	{
		if ( sync != sync_state::synced || fen.empty( ) )
			return false;

		if ( squares == current )
		{
			held_set	 = false;
			held_repeats = 0;
			held_changed = 0;

			if ( note == "holding the last position" )
				note = "synced";

			return false;
		}

		if ( cooling( ) && ( ( have_skip && squares == skip ) || in_past( squares ) ) )
		{
			note = "holding the last position";
			return false;
		}

		if ( held_set && squares == held )
		{
			++held_repeats;

			if ( held_repeats >= 6 && held_changed >= 2 && playable( squares ) )
			{
				held_set	 = false;
				held_repeats = 0;
				held_changed = 0;
				sync		 = sync_state::unsynced;
				note		 = "resynchronising";
				spdlog::info( "release hold" );
				return false;
			}

			note = "holding the last position";
			return false;
		}

		if ( at_start( squares ) )
		{
			reset_start( );
			return true;
		}

		auto changed = 0;

		for ( auto index = 0; index < 64; ++index )
		{
			if ( squares[ static_cast< std::size_t >( index ) ] != current[ static_cast< std::size_t >( index ) ] )
				++changed;
		}

		if ( follow( squares ) )
			return true;

		const std::array< char, 64 > departed = current;

		if ( restore( squares ) )
		{
			skip	  = departed;
			have_skip = true;
			held_set  = false;
			moved_at  = std::chrono::steady_clock::now( );

			if ( !played.empty( ) )
				played.pop_back( );

			spdlog::info( "undo" );
			return true;
		}

		if ( !held_set || held != squares )
			spdlog::info( "holding {}", changed );

		held		 = squares;
		held_set	 = true;
		held_repeats = 1;
		held_changed = changed;
		note		 = "holding the last position";
		return false;
	}
	catch ( const std::exception& failed )
	{
		spdlog::error( "tracker {}", failed.what( ) );
		note = "holding the last position";
		return false;
	}
}

auto lucky::tracker_t::white_to_move( ) const -> bool
{
	return fen.find( " w " ) != std::string::npos;
}

auto lucky::tracker_t::legal_count( ) const -> int
{
	if ( fen.empty( ) || sync == sync_state::none )
		return 0;

	chess::Board board( fen );

	chess::Movelist moves;
	chess::movegen::legalmoves( moves, board );
	return moves.size( );
}
