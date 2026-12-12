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

static auto profile_net( const lucky::settings_t& settings ) -> std::string
{
	if ( settings.engine == "stockfish" )
		return settings.net;

	if ( settings.engine == "lc0" )
		return settings.lc0_net;

	return { };
}

auto lucky::sync_lc0_rating( settings_t& settings ) -> void
{
	if ( settings.lc0_net == "maia-1100.pb.gz" )
	{
		settings.elo	   = 1100;
		settings.uncapped = false;
		return;
	}

	if ( settings.lc0_net == "maia-1500.pb.gz" )
	{
		settings.elo	   = 1500;
		settings.uncapped = false;
		return;
	}

	if ( settings.lc0_net == "maia-1900.pb.gz" )
	{
		settings.elo	   = 1900;
		settings.uncapped = false;
		return;
	}

	settings.elo	   = 3190;
	settings.uncapped = true;
}

auto lucky::store_profile( settings_t& settings ) -> void
{
	const auto net = profile_net( settings );

	for ( auto& row : settings.profiles )
	{
		if ( row.name != settings.engine )
			continue;

		row.elo		 = settings.elo;
		row.uncapped = settings.uncapped;
		row.net		 = net;
		return;
	}

	settings.profiles.push_back( engine_profile_t { settings.engine, settings.elo, settings.uncapped, net } );
}

auto lucky::load_profile( settings_t& settings ) -> bool
{
	for ( const auto& row : settings.profiles )
	{
		if ( row.name != settings.engine )
			continue;

		settings.elo	   = row.elo;
		settings.uncapped = row.uncapped;

		if ( settings.engine == "stockfish" )
			settings.net = row.net;
		else if ( settings.engine == "lc0" )
			settings.lc0_net = row.net;

		return true;
	}

	return false;
}

auto lucky::select_engine( settings_t& settings, std::string name ) -> void
{
	if ( name == "maia" )
		name = "lc0";

	store_profile( settings );
	settings.engine = std::move( name );

	if ( load_profile( settings ) )
		return;

	if ( settings.engine == "lc0" )
		sync_lc0_rating( settings );
	else
	{
		settings.elo	   = 3190;
		settings.uncapped = true;
	}

	store_profile( settings );
}

auto lucky::config_t::update( settings_t& next ) -> void
{
	store_profile( next );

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

	if ( incoming.profiles.empty( ) || !load_profile( incoming ) )
		store_profile( incoming );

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
