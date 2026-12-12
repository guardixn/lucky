#include "classifier.hxx"

#include <sdk/vision/board/board.hxx>
#include <spdlog/spdlog.h>

#include <opencv2/core.hpp>
#include <opencv2/dnn.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

static cv::dnn::Net piece_net;
static std::vector< float > piece_blob;
static constexpr float square_floor		= 0.55f;
static constexpr char class_piece[ 13 ] = { '.', 'P', 'N', 'B', 'R', 'Q', 'K', 'p', 'n', 'b', 'r', 'q', 'k' };

static auto pack_square( const std::uint8_t* bgra, const int width, const int column, const int row, const int image_w, const int image_h, float* planes ) -> void
{
	const auto box = lucky::square_at( column, row, image_w, image_h );

	for ( auto oy = 0; oy < lucky::feature_side; ++oy )
	{
		const auto y0 = box.y + oy * box.height / lucky::feature_side;
		auto y1		  = box.y + ( oy + 1 ) * box.height / lucky::feature_side;

		if ( y1 <= y0 )
			y1 = y0 + 1;

		for ( auto ox = 0; ox < lucky::feature_side; ++ox )
		{
			const auto x0 = box.x + ox * box.width / lucky::feature_side;
			auto x1		  = box.x + ( ox + 1 ) * box.width / lucky::feature_side;

			if ( x1 <= x0 )
				x1 = x0 + 1;

			auto blue = 0.0;
			auto green = 0.0;
			auto red = 0.0;

			auto seen = 0;

			for ( auto y = y0; y < y1; ++y )
			{
				const auto* pixel = bgra + ( static_cast< std::size_t >( y ) * static_cast< std::size_t >( width ) + static_cast< std::size_t >( x0 ) ) * 4;

				for ( auto x = x0; x < x1; ++x )
				{
					blue += pixel[ 0 ];
					green += pixel[ 1 ];
					red += pixel[ 2 ];
					pixel += 4;
					++seen;
				}
			}

			const auto scale = seen > 0 ? 1.f / ( 255.f * static_cast< float >( seen ) ) : 0.f;
			const auto index = oy * lucky::feature_side + ox;

			planes[ index ]							 = static_cast< float >( blue ) * scale;
			planes[ lucky::feature_size + index ]	 = static_cast< float >( green ) * scale;
			planes[ lucky::feature_size * 2 + index ] = static_cast< float >( red ) * scale;
		}
	}
}

static auto softmax_piece( const float* logits, float& confidence ) -> char
{
	auto peak = logits[ 0 ];

	for ( auto index = 1; index < 13; ++index )
		peak = std::max( peak, logits[ index ] );

	auto sum = 0.f;
	float probs[ 13 ] { };
	auto best = 0;

	for ( auto index = 0; index < 13; ++index )
	{
		probs[ index ] = std::exp( logits[ index ] - peak );
		sum += probs[ index ];

		if ( probs[ index ] > probs[ best ] )
			best = index;
	}

	confidence = sum > 0.f ? probs[ best ] / sum : 0.f;
	return class_piece[ best ];
}

auto lucky::net_t::load( const std::filesystem::path& file ) -> bool
{
	loaded = false;

	if ( !std::filesystem::exists( file ) )
		return false;

	try
	{
		piece_net = cv::dnn::readNetFromONNX( file.string( ) );

		if ( piece_net.empty( ) )
			return false;

		piece_net.setPreferableBackend( cv::dnn::DNN_BACKEND_OPENCV );
		piece_net.setPreferableTarget( cv::dnn::DNN_TARGET_CPU );

		piece_blob.assign( static_cast< std::size_t >( 64 * 3 * feature_size ), 0.f );

		loaded = true;
		spdlog::info( "piece net {}", file.string( ) );

		return true;
	}
	catch ( const cv::Exception& failed )
	{
		spdlog::error( "piece net {}", failed.what( ) );
		return false;
	}
}

auto lucky::net_t::ready( ) const -> bool
{
	return loaded;
}

auto lucky::net_t::classify( const std::uint8_t* bgra, const int width, const int height, const std::array< bool, 64 >& dirty, screen_t& screen ) -> bool
{
	if ( !loaded || bgra == nullptr )
		return false;

	int slots[ 64 ] { };
	auto count = 0;

	for ( auto index = 0; index < 64; ++index )
	{
		if ( !dirty[ static_cast< std::size_t >( index ) ] )
			continue;

		slots[ count ] = index;
		++count;
	}

	if ( count == 0 )
	{
		screen.ok = true;
		return true;
	}

	const auto plane = 3 * feature_size;

	for ( auto item = 0; item < count; ++item )
	{
		const auto index = slots[ item ];
		auto* dest		 = piece_blob.data( ) + static_cast< std::size_t >( item ) * static_cast< std::size_t >( plane );

		pack_square( bgra, width, index % 8, index / 8, width, height, dest );
	}

	const int sizes[ 4 ] = { count, 3, feature_side, feature_side };
	cv::Mat input( 4, sizes, CV_32F, piece_blob.data( ) );

	piece_net.setInput( input );
	cv::Mat output;

	try
	{
		output = piece_net.forward( );
	}
	catch ( const cv::Exception& failed )
	{
		spdlog::error( "piece net {}", failed.what( ) );
		return false;
	}

	if ( output.empty( ) || output.type( ) != CV_32F || !output.isContinuous( ) || output.total( ) < static_cast< std::size_t >( count ) * 13 )
		return false;

	const auto* logits = output.ptr< float >( 0 );
	std::array< float, 64 > gaps { };

	for ( auto index = 0; index < 64; ++index )
		gaps[ static_cast< std::size_t >( index ) ] = screen.gaps[ static_cast< std::size_t >( index ) ];

	for ( auto item = 0; item < count; ++item )
	{
		auto confidence = 0.f;

		const auto piece = softmax_piece( logits + static_cast< std::size_t >( item ) * 13, confidence );
		const auto index = slots[ item ];

		if ( confidence >= square_floor )
		{
			screen.pieces[ static_cast< std::size_t >( index ) ] = piece;
			gaps[ static_cast< std::size_t >( index ) ]			 = confidence;
		}
		else
			gaps[ static_cast< std::size_t >( index ) ] = 0.f;
	}

	const auto middle = gaps.begin( ) + 32;
	std::nth_element( gaps.begin( ), middle, gaps.end( ) );

	screen.gaps		  = gaps;
	screen.confidence = *middle;
	screen.ok		  = true;

	return true;
}
