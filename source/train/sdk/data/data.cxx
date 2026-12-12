#include "data.hxx"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <random>

struct color_t
{
	int red	  = 0;
	int green = 0;
	int blue  = 0;
};

static auto bgr( const color_t color ) -> cv::Scalar
{
	return cv::Scalar( color.blue, color.green, color.red );
}

static auto blend( cv::Mat& image, const cv::Scalar& color, const float alpha ) -> void
{
	cv::Mat overlay( image.size( ), image.type( ), color );
	cv::addWeighted( overlay, alpha, image, 1.f - alpha, 0.0, image );
}

static auto draw_piece( cv::Mat& image, const int label, const cv::Point center, const int size ) -> void
{
	if ( label == 0 || size < 4 )
		return;

	const bool white	  = label <= 6;
	const int kind		  = white ? label : label - 6;
	const cv::Scalar fill = white ? cv::Scalar( 245, 245, 245 ) : cv::Scalar( 35, 35, 35 );
	const cv::Scalar edge = white ? cv::Scalar( 20, 20, 20 ) : cv::Scalar( 230, 230, 230 );
	const int span		  = std::max( 4, size / 2 );

	if ( kind == 1 )
	{
		cv::circle( image, center, std::max( 2, span / 3 ), fill, cv::FILLED, cv::LINE_AA );
		cv::circle( image, center, std::max( 2, span / 3 ), edge, 1, cv::LINE_AA );
		cv::rectangle( image, cv::Point( center.x - span / 4, center.y ), cv::Point( center.x + span / 4, center.y + span / 2 ), fill, cv::FILLED );
	}
	else if ( kind == 2 )
	{
		const cv::Point points[] = {
			cv::Point( center.x - span / 2, center.y + span / 2 ),
			cv::Point( center.x, center.y - span / 2 ),
			cv::Point( center.x + span / 3, center.y ),
			cv::Point( center.x + span / 2, center.y + span / 2 ),
		};
		cv::fillConvexPoly( image, points, 4, fill, cv::LINE_AA );
	}
	else if ( kind == 3 )
	{
		const cv::Point points[] = {
			cv::Point( center.x, center.y - span / 2 ),
			cv::Point( center.x - span / 2, center.y + span / 3 ),
			cv::Point( center.x + span / 2, center.y + span / 3 ),
		};
		cv::fillConvexPoly( image, points, 3, fill, cv::LINE_AA );
		cv::circle( image, center, std::max( 2, span / 6 ), edge, 1, cv::LINE_AA );
	}
	else if ( kind == 4 )
	{
		cv::rectangle( image, cv::Point( center.x - span / 2, center.y - span / 4 ), cv::Point( center.x + span / 2, center.y + span / 2 ), fill, cv::FILLED );
		for ( int tooth = 0; tooth < 3; ++tooth )
		{
			const int left = center.x - span / 2 + tooth * span / 3;
			cv::rectangle( image, cv::Point( left, center.y - span / 2 ), cv::Point( left + span / 6, center.y - span / 5 ), fill, cv::FILLED );
		}
	}
	else if ( kind == 5 )
	{
		const cv::Point points[] = {
			cv::Point( center.x - span / 2, center.y + span / 2 ),
			cv::Point( center.x - span / 3, center.y - span / 5 ),
			cv::Point( center.x, center.y + span / 6 ),
			cv::Point( center.x + span / 3, center.y - span / 5 ),
			cv::Point( center.x + span / 2, center.y + span / 2 ),
		};
		cv::fillConvexPoly( image, points, 5, fill, cv::LINE_AA );
		for ( int ball = -1; ball <= 1; ++ball )
			cv::circle( image, cv::Point( center.x + ball * span / 3, center.y - span / 2 ), std::max( 2, span / 8 ), fill, cv::FILLED, cv::LINE_AA );
	}
	else
	{
		cv::rectangle( image, cv::Point( center.x - span / 6, center.y - span / 2 ), cv::Point( center.x + span / 6, center.y + span / 2 ), fill, cv::FILLED );
		cv::rectangle( image, cv::Point( center.x - span / 2, center.y - span / 8 ), cv::Point( center.x + span / 2, center.y + span / 8 ), fill, cv::FILLED );
	}
}

static auto render_square( const int label, const std::vector< cv::Mat >& neighbors, const color_t light, const color_t dark, std::mt19937& rng ) -> cv::Mat
{
	std::uniform_int_distribution< int > size_roll( 28, 128 );
	std::uniform_real_distribution< float > unit( 0.f, 1.f );
	const int size			= size_roll( rng );
	const int pad			= std::max( 3, size / 8 );
	const bool light_square = unit( rng ) < 0.5f;
	const int canvas_side	= size + pad * 2;
	cv::Mat canvas( canvas_side, canvas_side, CV_8UC3, bgr( light_square ? dark : light ) );
	cv::rectangle( canvas, cv::Rect( pad, pad, size, size ), bgr( light_square ? light : dark ), cv::FILLED );

	if ( unit( rng ) < 0.30f )
	{
		static constexpr color_t highlights[] = {
			{ 155, 199, 0 },
			{ 255, 255, 51 },
			{ 0, 155, 199 },
			{ 255, 60, 60 },
		};
		std::uniform_int_distribution< int > pick( 0, 3 );
		cv::Mat square = canvas( cv::Rect( pad, pad, size, size ) );
		blend( square, bgr( highlights[ pick( rng ) ] ), std::uniform_real_distribution< float >( 0.25f, 0.5f )( rng ) );
	}

	if ( !neighbors.empty( ) && unit( rng ) < 0.35f )
	{
		std::uniform_int_distribution< int > pick( 0, static_cast< int >( neighbors.size( ) ) - 1 );
		std::uniform_int_distribution< int > side( 0, 3 );
		const int neighbor = std::max( 8, static_cast< int >( size * std::uniform_real_distribution< float >( 0.78f, 0.97f )( rng ) ) );
		cv::Mat sprite;
		cv::resize( neighbors[ static_cast< std::size_t >( pick( rng ) ) ], sprite, cv::Size( neighbor, neighbor ), 0, 0, cv::INTER_AREA );
		const int which = side( rng );
		int x			= pad;
		int y			= pad;

		if ( which == 0 )
			y = pad - size;
		else if ( which == 1 )
			y = pad + size;
		else if ( which == 2 )
			x = pad - size;
		else
			x = pad + size;

		const int left	 = std::max( 0, x );
		const int top	 = std::max( 0, y );
		const int right	 = std::min( canvas_side, x + neighbor );
		const int bottom = std::min( canvas_side, y + neighbor );

		if ( right > left && bottom > top )
			sprite( cv::Rect( left - x, top - y, right - left, bottom - top ) ).copyTo( canvas( cv::Rect( left, top, right - left, bottom - top ) ) );
	}

	if ( label != 0 )
	{
		const float scale = std::uniform_real_distribution< float >( 0.75f, 0.97f )( rng );
		const int piece	  = std::max( 8, static_cast< int >( size * scale ) );
		const int jitter  = static_cast< int >( size * 0.06f );
		std::uniform_int_distribution< int > shift( -jitter, std::max( jitter, 0 ) );
		draw_piece( canvas, label, cv::Point( pad + size / 2 + shift( rng ), pad + size / 2 + shift( rng ) ), piece );
	}

	if ( unit( rng ) < ( label == 0 ? 0.15f : 0.10f ) )
	{
		cv::Mat square	= canvas( cv::Rect( pad, pad, size, size ) );
		const int shade = std::uniform_int_distribution< int >( 0, 90 )( rng );
		const cv::Scalar ink( shade, shade, shade );

		if ( label != 0 )
			cv::circle( square, cv::Point( size / 2, size / 2 ), std::max( 4, size / 2 - 2 ), ink, std::max( 2, size / 12 ), cv::LINE_AA );
		else
			cv::circle( square, cv::Point( size / 2, size / 2 ), std::max( 3, size / 6 ), ink, cv::FILLED, cv::LINE_AA );
	}

	if ( unit( rng ) < 0.08f )
	{
		const int x				 = static_cast< int >( std::uniform_real_distribution< float >( 0.1f, 0.7f )( rng ) * size ) + pad;
		const int y				 = static_cast< int >( std::uniform_real_distribution< float >( 0.1f, 0.6f )( rng ) * size ) + pad;
		const cv::Point cursor[] = {
			cv::Point( x, y ),
			cv::Point( x, y + size / 5 ),
			cv::Point( x + size / 16, y + size / 7 ),
			cv::Point( x + size / 8, y + size / 5 ),
		};
		cv::fillConvexPoly( canvas, cursor, 4, unit( rng ) < 0.5f ? cv::Scalar( 255, 255, 255 ) : cv::Scalar( 20, 20, 20 ), cv::LINE_AA );
	}

	std::uniform_int_distribution< int > offset( -pad, pad );
	const int dx = offset( rng );
	const int dy = offset( rng );
	cv::Mat cropped( size, size, CV_8UC3, bgr( light_square ? light : dark ) );
	const int sx = std::clamp( pad + dx, 0, canvas_side - 1 );
	const int sy = std::clamp( pad + dy, 0, canvas_side - 1 );
	const int sw = std::min( size, canvas_side - sx );
	const int sh = std::min( size, canvas_side - sy );
	canvas( cv::Rect( sx, sy, sw, sh ) ).copyTo( cropped( cv::Rect( 0, 0, sw, sh ) ) );

	const float alpha = std::uniform_real_distribution< float >( 0.85f, 1.15f )( rng );
	const float beta  = std::uniform_real_distribution< float >( -20.f, 20.f )( rng );
	cropped.convertTo( cropped, -1, alpha, beta );

	if ( unit( rng ) < 0.20f )
		cv::GaussianBlur( cropped, cropped, cv::Size( 3, 3 ), 0 );

	if ( unit( rng ) < 0.35f )
	{
		try
		{
			std::vector< std::uint8_t > encoded;
			const int quality = std::uniform_int_distribution< int >( 40, 90 )( rng );

			if ( cv::imencode( ".jpg", cropped, encoded, { cv::IMWRITE_JPEG_QUALITY, quality } ) )
			{
				const cv::Mat decoded = cv::imdecode( encoded, cv::IMREAD_COLOR );

				if ( !decoded.empty( ) )
					cropped = decoded;
			}
		}
		catch ( const cv::Exception& )
		{
		}
	}

	cv::Mat square;
	cv::resize( cropped, square, cv::Size( 48, 48 ), 0, 0, cv::INTER_AREA );
	return square;
}

static auto pack( const cv::Mat& square ) -> std::vector< float >
{
	std::vector< float > feature( 3 * 48 * 48 );

	for ( int y = 0; y < 48; ++y )
	{
		const auto* row = square.ptr< cv::Vec3b >( y );

		for ( int x = 0; x < 48; ++x )
		{
			const int index												 = y * 48 + x;
			feature[ static_cast< std::size_t >( index ) ]				 = row[ x ][ 0 ] / 255.f;
			feature[ static_cast< std::size_t >( 48 * 48 + index ) ]	 = row[ x ][ 1 ] / 255.f;
			feature[ static_cast< std::size_t >( 2 * 48 * 48 + index ) ] = row[ x ][ 2 ] / 255.f;
		}
	}

	return feature;
}

static auto sprite_for( const int label ) -> cv::Mat
{
	cv::Mat sprite( 96, 96, CV_8UC3, cv::Scalar( 0, 0, 0 ) );
	draw_piece( sprite, label, cv::Point( 48, 48 ), 72 );
	return sprite;
}

auto train::make_samples( const std::filesystem::path& pieces, const int per_class, const unsigned seed ) -> std::vector< sample_t >
{
	std::mt19937 rng( seed );
	static constexpr color_t themes[][ 2 ] = {
		{ { 240, 217, 181 }, { 181, 136, 99 } },
		{ { 238, 238, 210 }, { 118, 150, 86 } },
		{ { 240, 241, 240 }, { 120, 120, 125 } },
		{ { 235, 224, 206 }, { 170, 138, 109 } },
		{ { 255, 255, 255 }, { 88, 120, 170 } },
	};
	static constexpr const char* names[] = { "empty", "wP", "wN", "wB", "wR", "wQ", "wK", "bP", "bN", "bB", "bR", "bQ", "bK" };
	std::vector< std::vector< cv::Mat > > sets( 1 );
	sets[ 0 ].resize( 13 );

	for ( int label = 1; label < 13; ++label )
		sets[ 0 ][ static_cast< std::size_t >( label ) ] = sprite_for( label );

	if ( !pieces.empty( ) && std::filesystem::is_directory( pieces ) )
	{
		for ( const auto& entry : std::filesystem::directory_iterator( pieces ) )
		{
			if ( !entry.is_directory( ) )
				continue;

			std::vector< cv::Mat > loaded( 13 );
			bool ready = true;

			for ( int label = 1; label < 13; ++label )
			{
				const auto file = entry.path( ) / ( std::string( names[ label ] ) + ".png" );
				cv::Mat image	= cv::imread( file.string( ), cv::IMREAD_COLOR );

				if ( image.empty( ) )
				{
					ready = false;
					break;
				}

				loaded[ static_cast< std::size_t >( label ) ] = std::move( image );
			}

			if ( ready )
				sets.push_back( std::move( loaded ) );
		}
	}

	std::vector< sample_t > samples;
	samples.reserve( static_cast< std::size_t >( per_class * 13 ) );
	std::uniform_int_distribution< int > set_roll( 0, static_cast< int >( sets.size( ) ) - 1 );
	std::uniform_int_distribution< int > theme_roll( 0, 4 );

	for ( int label = 0; label < 13; ++label )
	{
		for ( int made = 0; made < per_class; ++made )
		{
			const int chosen = set_roll( rng );
			const int theme	 = theme_roll( rng );
			std::vector< cv::Mat > neighbors;

			for ( int other = 1; other < 13; ++other )
			{
				if ( other != label && !sets[ static_cast< std::size_t >( chosen ) ][ static_cast< std::size_t >( other ) ].empty( ) )
					neighbors.push_back( sets[ static_cast< std::size_t >( chosen ) ][ static_cast< std::size_t >( other ) ] );
			}

			sample_t sample;
			sample.label = label;
			sample.image = pack( render_square( label, neighbors, themes[ theme ][ 0 ], themes[ theme ][ 1 ], rng ) );
			samples.push_back( std::move( sample ) );
		}
	}

	std::shuffle( samples.begin( ), samples.end( ), rng );
	return samples;
}
