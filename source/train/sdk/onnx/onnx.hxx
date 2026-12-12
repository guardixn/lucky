#pragma once

#include <filesystem>
#include <vector>

namespace train
{
	struct weights_t
	{
		std::vector< float > conv_w[ 3 ];
		std::vector< float > conv_b[ 3 ];
		std::vector< float > linear_w;
		std::vector< float > linear_b;
	};

	auto write_onnx( const std::filesystem::path& path, const weights_t& weights ) -> bool;
}
