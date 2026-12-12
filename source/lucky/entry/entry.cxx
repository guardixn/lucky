#include <entry/entry.hxx>

#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/spdlog.h>

#include <filesystem>
#include <memory>

[[nodiscard]]
auto WINAPI wWinMain( HINSTANCE instance, HINSTANCE, PWSTR, int ) -> int
{
	SetProcessDpiAwarenessContext( DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 );

	wchar_t buffer[ MAX_PATH ] { };
	GetModuleFileNameW( nullptr, buffer, MAX_PATH );

	const auto root = std::filesystem::path( buffer ).parent_path( );
	auto sink		= std::make_shared< spdlog::sinks::basic_file_sink_mt >( ( root / "lucky.log" ).string( ), true );

	auto logger = std::make_shared< spdlog::logger >( "lucky", sink );
	logger->set_pattern( "%H:%M:%S [%l] %v" );
	logger->flush_on( spdlog::level::info );

	spdlog::set_default_logger( std::move( logger ) );
	spdlog::info( "start of new log" );

	return lucky::session_t::instance( ).run( instance );
}
