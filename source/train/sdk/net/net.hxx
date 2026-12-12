#pragma once

#include <sdk/data/data.hxx>

#include <filesystem>
#include <vector>

namespace train
{
	auto fit( const std::vector< sample_t >& data, int epochs, int batch, float lr, const std::filesystem::path& out ) -> float;
}
