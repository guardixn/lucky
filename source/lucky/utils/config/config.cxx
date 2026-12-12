#include "config.hxx"

#include <spdlog/spdlog.h>

#include <glaze/glaze.hpp>

#include <Windows.h>

#include <algorithm>
#include <thread>

auto lucky::config_t::directory( ) const -> std::filesystem::path
{
	const std::lock_guard lock( gate );
	return root;
}

auto lucky::config_t::get( ) const -> settings_t
{
	const std::lock_guard lock( gate );
	return settings;
}

auto lucky::config_t::update( const settings_t& next ) -> void
{
	const std::lock_guard lock( gate );
	settings = next;
}

auto lucky::config_t::install( ) -> void
{
	wchar_t buffer[ MAX_PATH ] { };
	GetModuleFileNameW( nullptr, buffer, MAX_PATH );

	root = std::filesystem::path( buffer ).parent_path( );
	SetCurrentDirectoryW( root.wstring( ).c_str( ) );

	const auto threads = std::max( 1, static_cast< int >( std::thread::hardware_concurrency( ) ) );
	settings.threads  = std::min( threads, 4 );

	load( );
}

auto lucky::config_t::load( ) -> void
{
	const auto path = root / "config.json";
	if ( !std::filesystem::exists( path ) )
		return;

	auto incoming = settings;
	std::string buffer;

	const auto error = glz::read_file_json( incoming, path.string( ), buffer );
	if ( error )
	{
		spdlog::error( "could not read {}", path.string( ) );
		return;
	}

	const std::lock_guard lock( gate );
	settings = std::move( incoming );
}

auto lucky::config_t::save( ) const -> void
{
	const auto path	  = directory( ) / "config.json";
	const auto stored = get( );

	std::error_code ignored;
	std::filesystem::create_directories( path.parent_path( ), ignored );

	std::string buffer;
	const auto error = glz::write_file_json( stored, path.string( ), buffer );

	if ( error )
		spdlog::error( "could not write {}", path.string( ) );
}
