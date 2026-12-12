#include <sdk/data/data.hxx>
#include <sdk/net/net.hxx>

#include <opencv2/dnn.hpp>

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>

static auto argument( const int argc, char** argv, const std::string& name, const std::string& fallback ) -> std::string
{
	for ( int index = 1; index + 1 < argc; ++index )
	{
		if ( argv[ index ] == name )
			return argv[ index + 1 ];
	}

	return fallback;
}

static auto number( const int argc, char** argv, const std::string& name, const int fallback ) -> int
{
	const auto text = argument( argc, argv, name, "" );
	return text.empty( ) ? fallback : std::stoi( text );
}

static auto real( const int argc, char** argv, const std::string& name, const float fallback ) -> float
{
	const auto text = argument( argc, argv, name, "" );
	return text.empty( ) ? fallback : std::stof( text );
}

auto main( int argc, char** argv ) -> int
{
	for ( int index = 1; index < argc; ++index )
	{
		if ( std::string( argv[ index ] ) == "--help" )
		{
			std::cout << "lucky-train --out piece_classifier.onnx --epochs 12 --per-class 160 --batch 64 --lr 0.001 --seed 0 --pieces <dir>\n";
			return 0;
		}
	}

	const std::filesystem::path out	   = argument( argc, argv, "--out", "piece_classifier.onnx" );
	const std::filesystem::path pieces = argument( argc, argv, "--pieces", "" );

	const auto epochs	 = number( argc, argv, "--epochs", 12 );
	const auto per_class = number( argc, argv, "--per-class", 160 );
	const auto batch	 = std::max( 1, number( argc, argv, "--batch", 64 ) );

	const auto lr	= real( argc, argv, "--lr", 0.001f );
	const auto seed = static_cast< unsigned >( number( argc, argv, "--seed", 0 ) );

	auto samples = train::make_samples( pieces, per_class, seed );
	if ( samples.empty( ) )
	{
		std::cerr << "no samples\n";
		return 1;
	}

	const float accuracy = train::fit( samples, epochs, batch, lr, out );
	std::cout << "best val acc " << accuracy << '\n';

	try
	{
		auto net = cv::dnn::readNetFromONNX( out.string( ) );
		if ( net.empty( ) )
		{
			std::cerr << "onnx did not load\n";
			return 1;
		}

		const int sizes[ 4 ] = { 1, 3, 48, 48 };
		cv::Mat input( 4, sizes, CV_32F, const_cast< float* >( samples.front( ).image.data( ) ) );

		net.setInput( input );
		const auto logits = net.forward( );

		if ( logits.total( ) != 13 )
		{
			std::cerr << "onnx output is " << logits.total( ) << "\n";
			return 1;
		}
	}
	catch ( const cv::Exception& failed )
	{
		std::cerr << failed.what( ) << '\n';
		return 1;
	}

	return 0;
}
