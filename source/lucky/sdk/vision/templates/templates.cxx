#include <sdk/vision/templates/templates.hxx>

#include <sdk/vision/board/board.hxx>

#include <glaze/glaze.hpp>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <array>
#include <cmath>

struct piece_meta_t
{
	float empty_variance = 0.f;
	float piece_variance = 0.f;
};

	static constexpr char piece_order[] = "PNBRQKpnbrqk";

	static auto file_for( const char piece ) -> std::string
	{
		const auto white = piece >= 'A' && piece <= 'Z';
		const auto lower = white ? static_cast< char >( piece - 'A' + 'a' ) : piece;
		auto name = std::string( white ? "w" : "b" );
		name.push_back( lower );
		name += ".png";
		return name;
	}

	static auto start_piece( const int index ) -> char
	{
		static constexpr char back[] = { 'R', 'N', 'B', 'Q', 'K', 'B', 'N', 'R' };
		const auto rank = index >> 3;
		const auto file = index & 7;

		if ( rank == 0 )
			return back[ file ];
		if ( rank == 1 )
			return 'P';
		if ( rank == 6 )
			return 'p';
		if ( rank == 7 )
			return static_cast< char >( back[ file ] - 'A' + 'a' );

		return '.';
	}

	static auto piece_slot( const char piece ) -> int
	{
		const auto* found = std::find( std::begin( piece_order ), std::end( piece_order ) - 1, piece );

		if ( found == std::end( piece_order ) - 1 )
			return -1;

		return static_cast< int >( found - std::begin( piece_order ) );
	}

	static auto write_feature( const std::filesystem::path& path, const std::vector< float >& feature ) -> bool
	{
		if ( feature.size( ) != lucky::feature_size )
			return false;

		cv::Mat image( lucky::feature_side, lucky::feature_side, CV_8U );

		for ( auto index = 0; index < lucky::feature_size; ++index )
		{
			const auto shifted = std::clamp( feature[ index ] + 128.f, 0.f, 255.f );
			image.at< unsigned char >( index / lucky::feature_side, index % lucky::feature_side ) = static_cast< unsigned char >( shifted );
		}

		return cv::imwrite( path.string( ), image );
	}

	static auto shape_of( const std::vector< float >& feature ) -> std::array< float, 4 >
	{
		std::array< float, 4 > bins { };

		if ( feature.size( ) != static_cast< std::size_t >( lucky::feature_size ) )
			return bins;

		auto peak = 0.f;

		for ( const auto value : feature )
			peak = std::max( peak, std::fabs( value ) );

		const auto floor = peak * 0.12f;

		for ( auto y = 1; y < lucky::feature_side - 1; ++y )
		{
			for ( auto x = 1; x < lucky::feature_side - 1; ++x )
			{
				const auto center = y * lucky::feature_side + x;
				const auto gx = feature[ static_cast< std::size_t >( center + 1 ) ] - feature[ static_cast< std::size_t >( center - 1 ) ];
				const auto gy = feature[ static_cast< std::size_t >( center + lucky::feature_side ) ] - feature[ static_cast< std::size_t >( center - lucky::feature_side ) ];
				const auto magnitude = std::fabs( gx ) + std::fabs( gy );

				if ( magnitude <= floor )
					continue;

				const auto horizontal = std::fabs( gx );
				const auto vertical = std::fabs( gy );

				if ( horizontal > vertical * 1.8f )
					bins[ 0 ] += magnitude;
				else if ( vertical > horizontal * 1.8f )
					bins[ 1 ] += magnitude;
				else if ( ( gx >= 0.f && gy >= 0.f ) || ( gx < 0.f && gy < 0.f ) )
					bins[ 2 ] += magnitude;
				else
					bins[ 3 ] += magnitude;
			}
		}

		auto length = 0.f;

		for ( const auto value : bins )
			length += value * value;

		length = std::sqrt( length );

		if ( length < 1.0e-4f )
			return bins;

		for ( auto& value : bins )
			value /= length;

		return bins;
	}

	static auto dot4( const std::array< float, 4 >& left, const std::array< float, 4 >& right ) -> float
	{
		return left[ 0 ] * right[ 0 ] + left[ 1 ] * right[ 1 ] + left[ 2 ] * right[ 2 ] + left[ 3 ] * right[ 3 ];
	}

	static auto read_feature( const std::filesystem::path& path, std::vector< float >& feature ) -> bool
	{
		auto image = cv::imread( path.string( ), cv::IMREAD_GRAYSCALE );

		if ( image.empty( ) || image.cols != lucky::feature_side || image.rows != lucky::feature_side )
			return false;

		feature.resize( lucky::feature_size );

		for ( auto index = 0; index < lucky::feature_size; ++index )
			feature[ index ] = static_cast< float >( image.at< unsigned char >( index / lucky::feature_side, index % lucky::feature_side ) ) - 128.f;

		lucky::normalize( feature );
		return true;
	}

auto lucky::templates_t::ready( ) const -> bool
{
	return loaded;
}

auto lucky::templates_t::load( const std::filesystem::path& directory ) -> bool
{
	loaded = false;
	piece_meta_t meta;
	std::string buffer;
	const auto error = glz::read_file_json( meta, ( directory / "meta.json" ).string( ), buffer );

	if ( error )
		return false;

	for ( auto index = 0; index < 12; ++index )
	{
		if ( !read_feature( directory / file_for( piece_order[ index ] ), pieces[ index ] ) )
			return false;
	}

	empty_variance = meta.empty_variance;
	piece_variance = meta.piece_variance;
	loaded		  = piece_variance > empty_variance;

	if ( loaded )
		bake( );

	return loaded;
}

auto lucky::templates_t::save( const std::filesystem::path& directory ) const -> bool
{
	if ( !loaded )
		return false;

	std::error_code ignored;
	std::filesystem::create_directories( directory, ignored );

	for ( auto index = 0; index < 12; ++index )
	{
		if ( !write_feature( directory / file_for( piece_order[ index ] ), pieces[ index ] ) )
			return false;
	}

	piece_meta_t meta { empty_variance, piece_variance };
	std::string buffer;
	return !glz::write_file_json( meta, ( directory / "meta.json" ).string( ), buffer );
}

struct opening_t
{
	bool ok = false;
	float gap = 0.f;
	std::array< std::vector< float >, 12 > pieces { };
	float empty_variance = 0.f;
	float piece_variance = 0.f;
};

static auto row_luma( const unsigned char* bgra, const int width, const int height, const int row ) -> float
{
	const auto square_w = width / 8;
	const auto square_h = height / 8;

	if ( square_w < 8 || square_h < 8 )
		return 0.f;

	auto sum = 0.0;
	auto count = 0;
	const auto top = row * square_h + square_h / 4;
	const auto bottom = row * square_h + ( square_h * 3 ) / 4;

	for ( auto column = 0; column < 8; ++column )
	{
		const auto left = column * square_w + square_w / 4;
		const auto right = column * square_w + ( square_w * 3 ) / 4;

		for ( auto y = top; y < bottom; ++y )
		{
			const auto* pixels = bgra + ( static_cast< std::size_t >( y ) * static_cast< std::size_t >( width ) + static_cast< std::size_t >( left ) ) * 4;

			for ( auto x = left; x < right; ++x )
			{
				sum += static_cast< double >( pixels[ 0 ] ) + static_cast< double >( pixels[ 1 ] ) + static_cast< double >( pixels[ 2 ] );
				pixels += 4;
				++count;
			}
		}
	}

	if ( count == 0 )
		return 0.f;

	return static_cast< float >( sum / static_cast< double >( count ) );
}

static auto read_opening( const unsigned char* bgra, const int width, const int height, const bool white_at_bottom ) -> opening_t
{
	opening_t opening;
	const auto square_w = width / 8;
	const auto square_h = height / 8;

	if ( square_w < 16 || square_h < 16 )
		return opening;

	std::array< std::vector< float >, 12 > sums { };
	std::array< int, 12 > counts { };

	for (auto& sum : sums )
		sum.assign( lucky::feature_size, 0.f );

	auto empty_sum = 0.0;
	auto piece_sum = 0.0;
	auto empty_count = 0;
	auto piece_count = 0;

	for ( auto row = 0; row < 8; ++row )
	{
		for ( auto column = 0; column < 8; ++column )
		{
			const auto patch = lucky::sample_square( bgra, width, height, column, row );

			if ( patch.feature.size( ) != lucky::feature_size )
				return opening;

			const auto piece = start_piece( lucky::board_index( row, column, white_at_bottom ) );

			if ( piece == '.' )
			{
				empty_sum += patch.variance;
				++empty_count;
				continue;
			}

			const auto slot = piece_slot( piece );

			if ( slot < 0 )
				continue;

			for ( auto index = 0; index < lucky::feature_size; ++index )
				sums[ slot ][ index ] += patch.feature[ index ];

			++counts[ slot ];
			piece_sum += patch.variance;
			++piece_count;
		}
	}

	if ( empty_count < 16 || piece_count == 0 )
		return opening;

	for ( auto slot = 0; slot < 12; ++slot )
	{
		if ( counts[ slot ] == 0 )
			return opening;

		for ( auto& value : sums[ slot ] )
			value /= static_cast< float >( counts[ slot ] );

		opening.pieces[ slot ] = sums[ slot ];
	}

	opening.empty_variance = static_cast< float >( empty_sum / empty_count );
	opening.piece_variance = static_cast< float >( piece_sum / piece_count );
	opening.gap			   = opening.piece_variance - opening.empty_variance;
	opening.ok			   = opening.gap > 0.f;
	return opening;
}

auto lucky::templates_t::learn( const unsigned char* bgra, const int width, const int height, const bool white_at_bottom, std::string& error ) -> bool
{
	auto side = white_at_bottom;
	return learn_opening( bgra, width, height, side, error );
}

auto lucky::templates_t::learn_opening( const unsigned char* bgra, const int width, const int height, bool& white_at_bottom, std::string& error ) -> bool
{
	const auto bright = row_luma( bgra, width, height, 6 ) + row_luma( bgra, width, height, 7 ) >= row_luma( bgra, width, height, 0 ) + row_luma( bgra, width, height, 1 );
	const auto first = read_opening( bgra, width, height, bright );
	const auto second = read_opening( bgra, width, height, !bright );
	const opening_t* chosen = nullptr;
	auto side = bright;

	if ( first.ok )
		chosen = &first;
	else if ( second.ok )
	{
		chosen = &second;
		side   = !bright;
	}

	if ( chosen == nullptr )
	{
		error = "not the start position";
		return false;
	}

	pieces		   = chosen->pieces;
	empty_variance = chosen->empty_variance;
	piece_variance = chosen->piece_variance;
	white_at_bottom = side;
	loaded		   = true;
	bake( );
	error.clear( );
	return true;
}

auto lucky::templates_t::absorb( const unsigned char* bgra, const int width, const int height, const std::array< char, 64 >& squares, const bool white_at_bottom ) -> bool
{
	if ( !loaded )
		return false;

	const auto square_w = width / 8;
	const auto square_h = height / 8;

	if ( square_w < 16 || square_h < 16 )
		return false;

	auto updated = 0;
	auto empty_sum = 0.0;
	auto empty_count = 0;

	for ( auto row = 0; row < 8; ++row )
	{
		for ( auto column = 0; column < 8; ++column )
		{
			const auto patch = sample_square( bgra, width, height, column, row );

			if ( patch.feature.size( ) != feature_size )
				continue;

			const auto index = board_index( row, column, white_at_bottom );
			const auto piece = squares[ static_cast< std::size_t >( index ) ];

			if ( piece == '.' || piece == '\0' )
			{
				empty_sum += patch.variance;
				++empty_count;
				continue;
			}

			const auto slot = piece_slot( piece );

			if ( slot < 0 || pieces[ slot ].size( ) != feature_size )
				continue;

			for ( auto feature = 0; feature < feature_size; ++feature )
				pieces[ slot ][ feature ] = pieces[ slot ][ feature ] * 0.65f + patch.feature[ static_cast< std::size_t >( feature ) ] * 0.35f;

			++updated;
		}
	}

	if ( updated < 8 )
		return false;

	if ( empty_count > 0 )
		empty_variance = empty_variance * 0.7f + static_cast< float >( empty_sum / empty_count ) * 0.3f;

	bake( );
	return true;
}

auto lucky::templates_t::bake( ) -> void
{
	for ( auto slot = 0; slot < 12; ++slot )
	{
		scored[ slot ] = pieces[ slot ];
		normalize( scored[ slot ] );
		shapes[ slot ] = shape_of( pieces[ slot ] );
	}
}

auto lucky::templates_t::classify( const unsigned char* bgra, const int width, const int height ) const -> screen_t
{
	screen_t result;

	if ( !loaded )
		return result;

	const auto square_w = width / 8;
	const auto square_h = height / 8;

	if ( square_w < 12 || square_h < 12 )
		return result;

	const auto span = std::max( piece_variance - empty_variance, 1.f );
	const auto cut = empty_variance + span * 0.15f;
	const auto room = std::max( cut - empty_variance, 1.f );
	std::array< float, 64 > gaps { };
	auto counted = 0;

	for ( auto row = 0; row < 8; ++row )
	{
		for ( auto column = 0; column < 8; ++column )
		{
			const auto patch = sample_square( bgra, width, height, column, row );
			const auto index = row * 8 + column;

			if ( patch.feature.size( ) != feature_size )
			{
				result.pieces[ index ] = '.';
				result.gaps[ index ]	= 0.f;
				gaps[ counted++ ]		= 0.f;
				continue;
			}

			if ( patch.variance < cut )
			{
				result.pieces[ index ] = '.';
				const auto gap = std::clamp( ( cut - patch.variance ) / room, 0.f, 1.f );
				result.gaps[ index ]	= gap;
				gaps[ counted++ ]		= gap;
				continue;
			}

			auto sample = patch.feature;
			normalize( sample );
			const auto form = shape_of( patch.feature );
			float images[ 12 ] { };
			float formed[ 12 ] { };
			auto best = -2.f;
			auto second = -2.f;
			auto best_slot = -1;
			auto second_slot = -1;

			for ( auto slot = 0; slot < 12; ++slot )
			{
				images[ slot ] = dot( sample, scored[ slot ] );
				formed[ slot ] = dot4( form, shapes[ slot ] );
				const auto score = images[ slot ] * 0.75f + formed[ slot ] * 0.25f;

				if ( score > best )
				{
					second		= best;
					second_slot = best_slot;
					best		= score;
					best_slot	= slot;
				}
				else if ( score > second )
				{
					second		= score;
					second_slot = slot;
				}
			}

			if ( best_slot >= 0 && second_slot >= 0 && ( best_slot < 6 ) == ( second_slot < 6 ) && images[ best_slot ] - images[ second_slot ] < 0.07f && formed[ second_slot ] > formed[ best_slot ] + 0.12f )
			{
				std::swap( best_slot, second_slot );
				std::swap( best, second );
			}

			result.pieces[ index ] = best_slot >= 0 ? piece_order[ best_slot ] : '.';
			auto gap = 0.f;

			if ( best_slot >= 0 )
			{
				const auto other_image = second_slot >= 0 ? images[ second_slot ] : images[ best_slot ];
				const auto other_form = second_slot >= 0 ? formed[ second_slot ] : formed[ best_slot ];
				gap						= std::max( 0.f, ( images[ best_slot ] - other_image ) * 0.75f + ( formed[ best_slot ] - other_form ) * 0.25f );

				if ( images[ best_slot ] < 0.30f )
					gap = 0.f;
			}

			result.gaps[ index ] = gap;
			gaps[ counted++ ]	  = gap;
		}
	}

	if ( counted > 0 )
	{
		const auto middle = gaps.begin( ) + counted / 2;
		std::nth_element( gaps.begin( ), middle, gaps.begin( ) + counted );
		result.confidence = *middle;
	}

	result.ok = true;
	return result;
}

auto lucky::templates_t::match( const unsigned char* bgra, const int width, const int height, const bool white_at_bottom ) const -> result_t
{
	const auto screen = classify( bgra, width, height );
	result_t result;
	result.ok		  = screen.ok;
	result.confidence = screen.confidence;

	if ( !screen.ok )
		return result;

	for ( auto row = 0; row < 8; ++row )
	{
		for ( auto column = 0; column < 8; ++column )
		{
			const auto from = row * 8 + column;
			const auto index = board_index( row, column, white_at_bottom );
			result.squares[ index ]	= screen.pieces[ from ];
			result.gaps[ index ]		= screen.gaps[ from ];
		}
	}

	return result;
}
