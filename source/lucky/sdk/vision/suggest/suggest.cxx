#include "suggest.hxx"

#include <algorithm>
#include <cmath>
#include <vector>

static auto deviation( const std::vector< float >& values ) -> float
{
	if ( values.empty( ) )
		return 0.f;

	auto mean = 0.0;

	for ( const auto value : values )
		mean += value;

	mean /= static_cast< double >( values.size( ) );
	auto sum = 0.0;

	for ( const auto value : values )
	{
		const auto delta = static_cast< double >( value ) - mean;
		sum += delta * delta;
	}

	return static_cast< float >( std::sqrt( sum / static_cast< double >( values.size( ) ) ) );
}

static auto nonmax( const std::vector< float >& values ) -> std::vector< float >
{
	auto out = values;
	const auto count		 = static_cast< int >( values.size( ) );

	for ( auto index = 0; index < count; ++index )
	{
		auto left  = 0.f,
			 right = 0.f;

		const auto have_left  = index > 0,
				   have_right = index < count - 2;

		if ( have_left )
		{
			const auto begin = std::max( 0, index - 5 );

			for ( auto cursor = begin; cursor < index; ++cursor )
				left = std::max( left, values[ static_cast< std::size_t >( cursor ) ] );
		}

		if ( have_right )
		{
			const auto end = std::min( count - 1, index + 5 );

			for ( auto cursor = index + 1; cursor < end; ++cursor )
				right = std::max( right, values[ static_cast< std::size_t >( cursor ) ] );
		}

		if ( ( have_left && values[ static_cast< std::size_t >( index ) ] < left ) || ( have_right && values[ static_cast< std::size_t >( index ) ] <= right ) )
			out[ static_cast< std::size_t >( index ) ] = 0.f;
	}

	return out;
}

static auto runs_of( const std::vector< int >& lines ) -> std::vector< std::vector< int > >
{
	std::vector< std::vector< int > > found;

	if ( static_cast< int >( lines.size( ) ) < 7 )
		return found;

	for ( auto first = 0; first + 1 < static_cast< int >( lines.size( ) ); ++first )
	{
		for ( auto second = first + 1; second < static_cast< int >( lines.size( ) ); ++second )
		{
			auto duplicate = false;

			for ( const auto& previous : found )
			{
				for ( auto cursor = 0; cursor + 1 < static_cast< int >( previous.size( ) ); ++cursor )
				{
					if ( lines[ static_cast< std::size_t >( first ) ] == previous[ static_cast< std::size_t >( cursor ) ] && lines[ static_cast< std::size_t >( second ) ] == previous[ static_cast< std::size_t >( cursor + 1 ) ] )
						duplicate = true;
				}
			}

			if ( duplicate )
				continue;

			const auto step = lines[ static_cast< std::size_t >( second ) ] - lines[ static_cast< std::size_t >( first ) ];
			if ( step < 5 )
				continue;

			std::vector< int > run;
			run.push_back( lines[ static_cast< std::size_t >( first ) ] );
			run.push_back( lines[ static_cast< std::size_t >( second ) ] );

			auto next  = run.back( ) + step;
			auto guard = 0;

			while ( guard < 16 )
			{
				auto best	  = run.back( ),
					 distance = 1000000;

				for ( const auto value : lines )
				{
					const auto gap = std::abs( value - next );

					if ( gap < distance )
					{
						distance = gap;
						best	 = value;
					}
				}

				if ( distance >= 5 || best <= run.back( ) )
					break;

				run.push_back( best );
				next = run.back( ) + step;

				++guard;
			}

			if ( static_cast< int >( run.size( ) ) >= 7 )
				found.push_back( std::move( run ) );
		}
	}

	return found;
}

static auto trim_run( std::vector< int >& run, std::vector< float >& weight ) -> void
{
	if ( static_cast< int >( run.size( ) ) <= 9 )
		return;

	while ( static_cast< int >( run.size( ) ) > 7 )
	{
		if ( weight.front( ) > weight.back( ) )
		{
			run.pop_back( );
			weight.pop_back( );
		}
		else
		{
			run.erase( run.begin( ) );
			weight.erase( weight.begin( ) );
		}
	}
}

static auto step_of( const std::vector< int >& run ) -> int
{
	std::vector< int > gaps;

	for ( std::size_t index = 1; index < run.size( ); ++index )
		gaps.push_back( run[ index ] - run[ index - 1 ] );

	if ( gaps.empty( ) )
		return 1;

	std::sort( gaps.begin( ), gaps.end( ) );
	return std::max( 1, gaps[ gaps.size( ) / 2 ] );
}

static auto score_box( const std::vector< float >& gray, const int width, const int x0, const int y0, const int x1, const int y1 ) -> float
{
	const auto box_w = x1 - x0;
	const auto box_h = y1 - y0;

	if ( box_w < 8 || box_h < 8 )
		return 0.f;

	const auto norm = 1.f / 64.f;
	auto sum = 0.f;

	for ( auto y = 0; y < 64; ++y )
	{
		const auto sy = std::clamp( y0 + y * box_h / 64, 0, static_cast< int >( gray.size( ) ) / std::max( width, 1 ) - 1 );

		for ( auto x = 0; x < 64; ++x )
		{
			const auto sx = std::clamp( x0 + x * box_w / 64, 0, width - 1 );
			const auto sign = ( ( x / 8 + y / 8 ) & 1 ) == 0 ? norm : -norm;
			sum += sign * gray[ static_cast< std::size_t >( sy ) * static_cast< std::size_t >( width ) + static_cast< std::size_t >( sx ) ];
		}
	}

	return std::fabs( sum );
}

auto lucky::suggest_board( const std::uint8_t* bgra, const int width, const int height ) -> board_box_t
{
	board_box_t box;

	if ( bgra == nullptr || width < 64 || height < 64 )
		return box;

	auto scale = 1;

	while ( width / scale > 960 || height / scale > 960 )
		++scale;

	const auto small_w = std::max( 8, width / scale );
	const auto small_h = std::max( 8, height / scale );
	std::vector< float > gray( static_cast< std::size_t >( small_w ) * static_cast< std::size_t >( small_h ) );

	for ( auto y = 0; y < small_h; ++y )
	{
		const auto sy = std::min( height - 1, y * scale );

		for ( auto x = 0; x < small_w; ++x )
		{
			const auto sx	  = std::min( width - 1, x * scale );
			const auto* pixel = bgra + ( static_cast< std::size_t >( sy ) * static_cast< std::size_t >( width ) + static_cast< std::size_t >( sx ) ) * 4;

			const auto blue	 = pixel[ 0 ] >= 169 ? 255.f : 0.f;
			const auto green = pixel[ 1 ] >= 169 ? 255.f : 0.f;
			const auto red	 = pixel[ 2 ] >= 169 ? 255.f : 0.f;

			gray[ static_cast< std::size_t >( y ) * static_cast< std::size_t >( small_w ) + static_cast< std::size_t >( x ) ] = blue * 0.114f + green * 0.587f + red * 0.299f;
		}
	}

	std::vector< float > row_pos( static_cast< std::size_t >( small_h ) );
	std::vector< float > row_neg( static_cast< std::size_t >( small_h ) );
	std::vector< float > col_pos( static_cast< std::size_t >( small_w ) );
	std::vector< float > col_neg( static_cast< std::size_t >( small_w ) );

	for ( auto y = 0; y < small_h; ++y )
	{
		for ( auto x = 0; x < small_w; ++x )
		{
			const auto at = [ & ]( const int px, const int py ) -> float {
				return gray[ static_cast< std::size_t >( py ) * static_cast< std::size_t >( small_w ) + static_cast< std::size_t >( px ) ];
			};

			const auto dx = x == 0 ? at( 1, y ) - at( 0, y ) : ( x == small_w - 1 ? at( x, y ) - at( x - 1, y ) : ( at( x + 1, y ) - at( x - 1, y ) ) * 0.5f );
			const auto dy = y == 0 ? at( x, 1 ) - at( x, 0 ) : ( y == small_h - 1 ? at( x, y ) - at( x, y - 1 ) : ( at( x, y + 1 ) - at( x, y - 1 ) ) * 0.5f );
			if ( dy >= 0.f )
				row_pos[ static_cast< std::size_t >( y ) ] += dy;
			else
				row_neg[ static_cast< std::size_t >( y ) ] -= dy;

			if ( dx >= 0.f )
				col_pos[ static_cast< std::size_t >( x ) ] += dx;
			else
				col_neg[ static_cast< std::size_t >( x ) ] -= dx;
		}
	}

	std::vector< float > hough_y( static_cast< std::size_t >( small_h ) );
	std::vector< float > hough_x( static_cast< std::size_t >( small_w ) );

	for ( auto y = 0; y < small_h; ++y )
		hough_y[ static_cast< std::size_t >( y ) ] = row_pos[ static_cast< std::size_t >( y ) ] * row_neg[ static_cast< std::size_t >( y ) ];

	for ( auto x = 0; x < small_w; ++x )
		hough_x[ static_cast< std::size_t >( x ) ] = col_pos[ static_cast< std::size_t >( x ) ] * col_neg[ static_cast< std::size_t >( x ) ];

	const auto noise = std::min( deviation( hough_y ) / static_cast< float >( small_h ), deviation( hough_x ) / static_cast< float >( small_w ) );
	if ( noise < 8000.f )
		return box;

	hough_y = nonmax( hough_y );
	hough_x = nonmax( hough_x );

	const auto peak_y = *std::max_element( hough_y.begin( ), hough_y.end( ) );
	const auto peak_x = *std::max_element( hough_x.begin( ), hough_x.end( ) );

	if ( peak_y <= 0.f || peak_x <= 0.f )
		return box;

	std::vector< int > lines_y;
	std::vector< int > lines_x;
	std::vector< float > vals_y;
	std::vector< float > vals_x;

	for ( auto y = 0; y < small_h; ++y )
	{
		hough_y[ static_cast< std::size_t >( y ) ] /= peak_y;

		if ( hough_y[ static_cast< std::size_t >( y ) ] >= 0.2f )
		{
			lines_y.push_back( y );
			vals_y.push_back( hough_y[ static_cast< std::size_t >( y ) ] );
		}
	}

	for ( auto x = 0; x < small_w; ++x )
	{
		hough_x[ static_cast< std::size_t >( x ) ] /= peak_x;

		if ( hough_x[ static_cast< std::size_t >( x ) ] >= 0.2f )
		{
			lines_x.push_back( x );
			vals_x.push_back( hough_x[ static_cast< std::size_t >( x ) ] );
		}
	}

	auto seqs_y = runs_of( lines_y );
	auto seqs_x = runs_of( lines_x );
	if ( seqs_y.empty( ) || seqs_x.empty( ) )
		return box;

	std::vector< std::vector< float > > weights_y( seqs_y.size( ) );
	std::vector< std::vector< float > > weights_x( seqs_x.size( ) );

	for ( std::size_t index = 0; index < seqs_y.size( ); ++index )
	{
		for ( const auto line : seqs_y[ index ] )
		{
			const auto found = std::find( lines_y.begin( ), lines_y.end( ), line );

			if ( found != lines_y.end( ) )
				weights_y[ index ].push_back( vals_y[ static_cast< std::size_t >( found - lines_y.begin( ) ) ] );
		}

		trim_run( seqs_y[ index ], weights_y[ index ] );
	}

	for ( std::size_t index = 0; index < seqs_x.size( ); ++index )
	{
		for ( const auto line : seqs_x[ index ] )
		{
			const auto found = std::find( lines_x.begin( ), lines_x.end( ), line );

			if ( found != lines_x.end( ) )
				weights_x[ index ].push_back( vals_x[ static_cast< std::size_t >( found - lines_x.begin( ) ) ] );
		}

		trim_run( seqs_x[ index ], weights_x[ index ] );
	}

	auto best_y = 0, best_x = 0;
	auto best_weight_y = -1.f, best_weight_x = -1.f;

	for ( std::size_t index = 0; index < weights_y.size( ); ++index )
	{
		auto mean = 0.f;

		for ( const auto value : weights_y[ index ] )
			mean += value;

		if ( !weights_y[ index ].empty( ) )
			mean /= static_cast< float >( weights_y[ index ].size( ) );

		if ( mean > best_weight_y )
		{
			best_weight_y = mean;
			best_y		  = static_cast< int >( index );
		}
	}

	for ( std::size_t index = 0; index < weights_x.size( ); ++index )
	{
		auto mean = 0.f;

		for ( const auto value : weights_x[ index ] )
			mean += value;

		if ( !weights_x[ index ].empty( ) )
			mean /= static_cast< float >( weights_x[ index ].size( ) );

		if ( mean > best_weight_x )
		{
			best_weight_x = mean;
			best_x		  = static_cast< int >( index );
		}
	}

	const auto& rows = seqs_y[ static_cast< std::size_t >( best_y ) ];
	const auto& cols = seqs_x[ static_cast< std::size_t >( best_x ) ];

	if ( rows.size( ) < 7 || cols.size( ) < 7 )
		return box;

	const auto dy = step_of( rows );
	const auto dx = step_of( cols );
	auto best = -1.f;
	auto left = 0;
	auto top = 0;
	auto right = 0;
	auto bottom = 0;

	for ( auto y = 0; y + 6 < static_cast< int >( rows.size( ) ); ++y )
	{
		for ( auto x = 0; x + 6 < static_cast< int >( cols.size( ) ); ++x )
		{
			const auto x0 = cols[ static_cast< std::size_t >( x ) ] - dx;
			const auto y0 = rows[ static_cast< std::size_t >( y ) ] - dy;
			const auto x1 = cols[ static_cast< std::size_t >( x + 6 ) ] + dx;
			const auto y1 = rows[ static_cast< std::size_t >( y + 6 ) ] + dy;
			const auto got = score_box( gray, small_w, x0, y0, x1, y1 );

			if ( got > best )
			{
				best   = got;
				left   = x0;
				top	   = y0;
				right  = x1;
				bottom = y1;
			}
		}
	}

	if ( best < 0.f )
		return box;

	const auto full_w = std::max( 0, ( right - left ) * scale );
	const auto full_h = std::max( 0, ( bottom - top ) * scale );

	if ( full_w < 64 || full_h < 64 )
		return box;

	const auto ratio = static_cast< float >( full_w ) / static_cast< float >( full_h );

	if ( std::fabs( 1.f - ratio ) > 0.05f )
		return box;

	box.x	   = std::clamp( left * scale, 0, width - 1 );
	box.y	   = std::clamp( top * scale, 0, height - 1 );
	box.width  = std::min( full_w, width - box.x );
	box.height = std::min( full_h, height - box.y );
	box.ok	   = box.width >= 64 && box.height >= 64;
	return box;
}
