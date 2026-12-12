#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace train
{
	struct sample_t
	{
		std::vector< float > image;
		int label = 0;
	};

	auto make_samples( const std::filesystem::path& pieces, int per_class, unsigned seed ) -> std::vector< sample_t >;
}
