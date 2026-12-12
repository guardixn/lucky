#include <sdk/vision/board/board.hxx>

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

auto lucky::board_index( const int row, const int column, const bool white_at_bottom ) -> int
{
	const auto file = white_at_bottom ? column : 7 - column;
	const auto rank = white_at_bottom ? 7 - row : row;
	return rank * 8 + file;
}

auto lucky::normalize( std::vector< float >& feature ) -> void
{
	auto sum = 0.0;

	for ( const auto value : feature )
		sum += static_cast< double >( value ) * static_cast< double >( value );

	const auto length = std::sqrt( sum );

	if ( length < 1.0e-4 )
		return;

	for ( auto& value : feature )
		value = static_cast< float >( value / length );
}

auto lucky::dot( const std::vector< float >& left, const std::vector< float >& right ) -> float
{
	if ( left.size( ) != right.size( ) )
		return 0.f;

	auto sum = 0.f;

	for ( std::size_t index = 0; index < left.size( ); ++index )
		sum += left[ index ] * right[ index ];

	return sum;
}

auto lucky::square_at( const int column, const int row, const int width, const int height ) -> square_t
{
	square_t box;

	if ( column < 0 || row < 0 || column > 7 || row > 7 || width < 8 || height < 8 )
		return box;

	box.x	   = column * width / 8;
	box.y	   = row * height / 8;
	box.width  = ( column + 1 ) * width / 8 - box.x;
	box.height = ( row + 1 ) * height / 8 - box.y;
	return box;
}

auto lucky::changed_squares( const std::uint8_t* left, const std::uint8_t* right, const int width, const int height, std::array< bool, 64 >& dirty ) -> int
{
	dirty.fill( false );

	if ( left == nullptr || right == nullptr || width < 8 || height < 8 )
		return 64;

	auto count = 0;

	for ( auto row = 0; row < 8; ++row )
	{
		for ( auto column = 0; column < 8; ++column )
		{
			const auto box = square_at( column, row, width, height );
			auto trim_x	   = box.width * 15 / 100;
			auto trim_y	   = box.height * 15 / 100;

			if ( trim_x < 1 )
				trim_x = 1;
			if ( trim_y < 1 )
				trim_y = 1;
			if ( box.width <= trim_x * 2 || box.height <= trim_y * 2 )
			{
				trim_x = 0;
				trim_y = 0;
			}

			const auto x0	 = box.x + trim_x;
			const auto x1	 = box.x + box.width - trim_x;
			const auto y0	 = box.y + trim_y;
			const auto y1	 = box.y + box.height - trim_y;
			std::int64_t sum = 0;
			auto seen		 = 0;

			for ( auto y = y0; y < y1; ++y )
			{
				const auto* from = left + ( static_cast< std::size_t >( y ) * static_cast< std::size_t >( width ) + static_cast< std::size_t >( x0 ) ) * 4;
				const auto* to	 = right + ( static_cast< std::size_t >( y ) * static_cast< std::size_t >( width ) + static_cast< std::size_t >( x0 ) ) * 4;

				for ( auto x = x0; x < x1; ++x )
				{
					sum += std::abs( static_cast< int >( from[ 0 ] ) - static_cast< int >( to[ 0 ] ) );
					sum += std::abs( static_cast< int >( from[ 1 ] ) - static_cast< int >( to[ 1 ] ) );
					sum += std::abs( static_cast< int >( from[ 2 ] ) - static_cast< int >( to[ 2 ] ) );
					from += 4;
					to += 4;
					++seen;
				}
			}

			const auto mean = seen > 0 ? static_cast< float >( sum ) / static_cast< float >( seen * 3 ) : 0.f;

			if ( mean > change_mean )
			{
				dirty[ static_cast< std::size_t >( row * 8 + column ) ] = true;
				++count;
			}
		}
	}

	return count;
}

auto lucky::sample_square( const unsigned char* bgra, const int width, const int height, const int column, const int row ) -> patch_t
{
	patch_t patch;
	const auto box = square_at( column, row, width, height );

	if ( bgra == nullptr || box.width < 12 || box.height < 12 )
		return patch;

	if ( box.x + box.width > width || box.y + box.height > height )
		return patch;

	cv::Mat view( height, width, CV_8UC4, const_cast< unsigned char* >( bgra ) );
	auto square = view( cv::Rect( box.x, box.y, box.width, box.height ) );
	cv::Mat gray;
	cv::cvtColor( square, gray, cv::COLOR_BGRA2GRAY );

	const auto border = std::max( 1, std::min( gray.cols, gray.rows ) / 10 );

	if ( gray.cols <= border * 2 || gray.rows <= border * 2 )
		return patch;

	auto background_sum	  = 0.0;
	auto background_count = 0;

	for ( auto y = 0; y < gray.rows; ++y )
	{
		const auto* row_pixels = gray.ptr< unsigned char >( y );

		for ( auto x = 0; x < gray.cols; ++x )
		{
			const auto edge = x < border || y < border || x >= gray.cols - border || y >= gray.rows - border;

			if ( !edge )
				continue;

			background_sum += row_pixels[ x ];
			++background_count;
		}
	}

	const auto background = background_count > 0 ? static_cast< float >( background_sum / background_count ) : 0.f;
	auto center			  = gray( cv::Rect( border, border, gray.cols - border * 2, gray.rows - border * 2 ) );
	cv::Scalar mean;
	cv::Scalar deviation;
	cv::meanStdDev( center, mean, deviation );
	patch.variance = static_cast< float >( deviation[ 0 ] * deviation[ 0 ] );

	cv::Mat residual;
	center.convertTo( residual, CV_32F );
	residual -= background;

	cv::Mat resized;
	cv::resize( residual, resized, cv::Size( feature_side, feature_side ), 0.0, 0.0, cv::INTER_AREA );
	patch.feature.assign( resized.begin< float >( ), resized.end< float >( ) );
	return patch;
}
