#include "capture.hxx"

#include <Windows.h>
#include <dwmapi.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <string>

struct seek_t
{
	std::string process;
	HWND best = nullptr;
	int area  = 0;
};

struct pick_t
{
	POINT cursor { };
	HWND best = nullptr;
};

static auto lower_copy( std::string text ) -> std::string
{
	for ( auto& ch : text )
	{
		if ( ch >= 'A' && ch <= 'Z' )
			ch = static_cast< char >( ch - 'A' + 'a' );
	}

	return text;
}

static auto same_name( const std::string& left, const std::string& right ) -> bool
{
	return lower_copy( left ) == lower_copy( right );
}

static auto rejected( HWND window ) -> bool
{
	if ( window == nullptr || IsWindowVisible( window ) == FALSE || IsIconic( window ) != FALSE )
		return true;

	DWORD cloaked = 0;

	if ( SUCCEEDED( DwmGetWindowAttribute( window, DWMWA_CLOAKED, &cloaked, sizeof( cloaked ) ) ) && cloaked != 0 )
		return true;

	wchar_t name[ 64 ] { };
	GetClassNameW( window, name, 64 );
	auto cls = std::wstring( name );

	for ( auto& ch : cls )
	{
		if ( ch >= L'A' && ch <= L'Z' )
			ch = static_cast< wchar_t >( ch - L'A' + L'a' );
	}

	if ( cls == L"progman" || cls == L"workerw" || cls == L"shell_traywnd" || cls == L"luck" || cls == L"luck_bounds" || cls == L"luck_arrows" )
		return true;

	if ( cls.find( L"tooltip" ) != std::wstring::npos || cls.find( L"shadow" ) != std::wstring::npos )
		return true;

	DWORD pid = 0;
	GetWindowThreadProcessId( window, &pid );
	return pid == GetCurrentProcessId( );
}

static auto process_name( HWND window ) -> std::string
{
	DWORD pid = 0;
	GetWindowThreadProcessId( window, &pid );

	if ( pid == 0 )
		return { };

	auto process = OpenProcess( PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid );

	if ( process == nullptr )
		return { };

	wchar_t path[ MAX_PATH ] { };
	auto size = DWORD { MAX_PATH };
	std::string name;

	if ( QueryFullProcessImageNameW( process, 0, path, &size ) != FALSE )
		name = std::filesystem::path( path ).filename( ).string( );

	CloseHandle( process );
	return name;
}

static auto frame_of( HWND window ) -> RECT
{
	RECT bounds { };

	if ( FAILED( DwmGetWindowAttribute( window, DWMWA_EXTENDED_FRAME_BOUNDS, &bounds, sizeof( bounds ) ) ) )
		GetWindowRect( window, &bounds );

	return bounds;
}

static auto describe( HWND window ) -> lucky::window_t
{
	lucky::window_t result;

	if ( window == nullptr || rejected( window ) )
		return result;

	const auto bounds = frame_of( window );
	result.handle	  = window;
	result.process	  = process_name( window );
	result.origin_x	  = bounds.left;
	result.origin_y	  = bounds.top;
	result.width	  = bounds.right - bounds.left;
	result.height	  = bounds.bottom - bounds.top;

	if ( result.process.empty( ) || result.width < 64 || result.height < 64 )
		return { };

	return result;
}

static auto CALLBACK pick_window( HWND window, LPARAM param ) -> BOOL
{
	auto* pick = reinterpret_cast< pick_t* >( param );

	if ( pick == nullptr || pick->best != nullptr )
		return TRUE;

	const auto described = describe( window );

	if ( described.handle == nullptr )
		return TRUE;

	RECT bounds { described.origin_x, described.origin_y, described.origin_x + described.width, described.origin_y + described.height };

	if ( PtInRect( &bounds, pick->cursor ) == FALSE )
		return TRUE;

	pick->best = window;
	return FALSE;
}

static auto CALLBACK seek_window( HWND window, LPARAM param ) -> BOOL
{
	auto* seek = reinterpret_cast< seek_t* >( param );

	if ( seek == nullptr || rejected( window ) )
		return TRUE;

	const auto described = describe( window );

	if ( described.handle == nullptr || !same_name( described.process, seek->process ) )
		return TRUE;

	const auto area = described.width * described.height;

	if ( area > seek->area )
	{
		seek->area = area;
		seek->best = window;
	}

	return TRUE;
}

static auto blank( const std::vector< std::uint8_t >& pixels ) -> bool
{
	if ( pixels.size( ) < 4 )
		return true;

	const auto step = std::max< std::size_t >( 4, pixels.size( ) / 256 );

	for ( std::size_t index = 0; index + 3 < pixels.size( ); index += step )
	{
		if ( pixels[ index ] > 8 || pixels[ index + 1 ] > 8 || pixels[ index + 2 ] > 8 )
			return false;
	}

	return true;
}

struct surface_t
{
	HDC screen		 = nullptr;
	HDC memory		 = nullptr;
	HBITMAP bitmap	 = nullptr;
	HGDIOBJ previous = nullptr;
	std::uint8_t* bits = nullptr;
	int width		 = 0;
	int height		 = 0;
	std::vector< std::uint8_t > crop;

	~surface_t( )
	{
		release( );
	}

	auto release( ) -> void
	{
		if ( memory != nullptr && previous != nullptr )
			SelectObject( memory, previous );

		if ( bitmap != nullptr )
			DeleteObject( bitmap );

		if ( memory != nullptr )
			DeleteDC( memory );

		if ( screen != nullptr )
			ReleaseDC( nullptr, screen );

		screen	 = nullptr;
		memory	 = nullptr;
		bitmap	 = nullptr;
		previous = nullptr;
		bits	 = nullptr;
		width	 = 0;
		height	 = 0;
	}
};

static surface_t surface;

static auto ensure_surface( const int width, const int height ) -> bool
{
	if ( surface.memory != nullptr && surface.bits != nullptr && surface.width == width && surface.height == height )
		return true;

	surface.release( );

	surface.screen = GetDC( nullptr );

	if ( surface.screen == nullptr )
		return false;

	surface.memory = CreateCompatibleDC( surface.screen );

	if ( surface.memory == nullptr )
	{
		surface.release( );
		return false;
	}

	BITMAPINFO info { };
	info.bmiHeader.biSize		 = sizeof( BITMAPINFOHEADER );
	info.bmiHeader.biWidth		 = width;
	info.bmiHeader.biHeight		 = -height;
	info.bmiHeader.biPlanes		 = 1;
	info.bmiHeader.biBitCount	 = 32;
	info.bmiHeader.biCompression = BI_RGB;

	void* bits	   = nullptr;
	surface.bitmap = CreateDIBSection( surface.memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0 );

	if ( surface.bitmap == nullptr || bits == nullptr )
	{
		surface.release( );
		return false;
	}

	surface.previous = SelectObject( surface.memory, surface.bitmap );
	surface.bits	 = static_cast< std::uint8_t* >( bits );
	surface.width	 = width;
	surface.height	 = height;
	return true;
}

static auto read_rows( const int full_w, const int crop_x, const int crop_y, const int width, const int height, std::uint8_t* dest ) -> void
{
	const auto stride = static_cast< std::size_t >( full_w ) * 4;
	const auto row = static_cast< std::size_t >( width ) * 4;

	for ( auto line = 0; line < height; ++line )
	{
		const auto* source = surface.bits + ( static_cast< std::size_t >( crop_y + line ) * stride ) + static_cast< std::size_t >( crop_x ) * 4;
		std::memcpy( dest + static_cast< std::size_t >( line ) * row, source, row );
	}
}

auto lucky::window_at( const int x, const int y ) -> window_t
{
	pick_t pick;
	pick.cursor.x = x;
	pick.cursor.y = y;
	EnumWindows( pick_window, reinterpret_cast< LPARAM >( &pick ) );
	return describe( pick.best );
}

auto lucky::window_bind( void* handle, const std::string& process ) -> window_t
{
	auto* window = static_cast< HWND >( handle );

	if ( window == nullptr || IsWindow( window ) == FALSE )
		return { };

	const auto described = describe( window );

	if ( described.handle == nullptr || !same_name( described.process, process ) )
		return { };

	return described;
}

auto lucky::window_find( const std::string& process ) -> window_t
{
	if ( process.empty( ) )
		return { };

	seek_t seek;
	seek.process = process;
	EnumWindows( seek_window, reinterpret_cast< LPARAM >( &seek ) );
	return describe( seek.best );
}

auto lucky::capture_window( void* handle, const int x, const int y, int width, int height ) -> shot_t
{
	shot_t shot;
	auto* window = static_cast< HWND >( handle );

	if ( window == nullptr || IsWindow( window ) == FALSE || width < 8 || height < 8 )
		return shot;

	RECT outer { };

	if ( GetWindowRect( window, &outer ) == FALSE )
		return shot;

	const auto frame = frame_of( window );
	const auto full_w = outer.right - outer.left;
	const auto full_h = outer.bottom - outer.top;
	const auto inset_x = frame.left - outer.left;
	const auto inset_y = frame.top - outer.top;
	auto crop_x = inset_x + x;
	auto crop_y = inset_y + y;

	if ( full_w < 8 || full_h < 8 )
		return shot;

	if ( crop_x < 0 )
	{
		width += crop_x;
		crop_x = 0;
	}

	if ( crop_y < 0 )
	{
		height += crop_y;
		crop_y = 0;
	}

	if ( crop_x + width > full_w )
		width = full_w - crop_x;
	if ( crop_y + height > full_h )
		height = full_h - crop_y;
	if ( width < 64 || height < 64 )
		return shot;

	if ( !ensure_surface( full_w, full_h ) )
		return shot;

	if ( PrintWindow( window, surface.memory, PW_RENDERFULLCONTENT ) == FALSE )
		return shot;

	const auto bytes = static_cast< std::size_t >( width ) * static_cast< std::size_t >( height ) * 4;

	if ( surface.crop.size( ) != bytes )
		surface.crop.resize( bytes );

	read_rows( full_w, crop_x, crop_y, width, height, surface.crop.data( ) );

	if ( blank( surface.crop ) )
		return shot;

	shot.bgra	  = surface.crop.data( );
	shot.width	  = width;
	shot.height	  = height;
	shot.window	  = surface.bits;
	shot.window_w = full_w;
	shot.window_h = full_h;
	shot.inset_x  = inset_x;
	shot.inset_y  = inset_y;
	shot.ok		  = true;
	return shot;
}

auto lucky::capture( const int x, const int y, const int width, const int height ) -> std::optional< image_t >
{
	if ( width < 8 || height < 8 )
		return std::nullopt;

	auto screen = GetDC( nullptr );

	if ( screen == nullptr )
		return std::nullopt;

	auto memory = CreateCompatibleDC( screen );

	if ( memory == nullptr )
	{
		ReleaseDC( nullptr, screen );
		return std::nullopt;
	}

	BITMAPINFO info { };
	info.bmiHeader.biSize		 = sizeof( BITMAPINFOHEADER );
	info.bmiHeader.biWidth		 = width;
	info.bmiHeader.biHeight		 = -height;
	info.bmiHeader.biPlanes		 = 1;
	info.bmiHeader.biBitCount	 = 32;
	info.bmiHeader.biCompression = BI_RGB;
	void* bits					 = nullptr;
	auto bitmap = CreateDIBSection( memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0 );

	if ( bitmap == nullptr || bits == nullptr )
	{
		DeleteDC( memory );
		ReleaseDC( nullptr, screen );
		return std::nullopt;
	}

	auto previous = SelectObject( memory, bitmap );

	if ( BitBlt( memory, 0, 0, width, height, screen, x, y, SRCCOPY | CAPTUREBLT ) == FALSE )
	{
		SelectObject( memory, previous );
		DeleteObject( bitmap );
		DeleteDC( memory );
		ReleaseDC( nullptr, screen );
		return std::nullopt;
	}

	image_t image;
	image.width	 = width;
	image.height = height;
	image.bgra.resize( static_cast< std::size_t >( width ) * static_cast< std::size_t >( height ) * 4 );
	std::memcpy( image.bgra.data( ), bits, image.bgra.size( ) );
	SelectObject( memory, previous );
	DeleteObject( bitmap );
	DeleteDC( memory );
	ReleaseDC( nullptr, screen );

	if ( blank( image.bgra ) )
		return std::nullopt;

	return image;
}
