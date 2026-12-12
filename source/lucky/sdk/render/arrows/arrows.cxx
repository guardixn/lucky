#include "arrows.hxx"

#include <algorithm>
#include <cmath>
#include <cstring>

struct ink_t
{
	int red	  = 0;
	int green = 0;
	int blue  = 0;
	int alpha = 0;
};

static auto blend( std::uint8_t* pixel, const ink_t& ink, const float cover ) -> void
{
	const auto alpha = static_cast< int >( static_cast< float >( ink.alpha ) * std::clamp( cover, 0.f, 1.f ) );
	if ( alpha <= 0 )
		return;

	const auto inverse = 255 - alpha;

	pixel[ 0 ] = static_cast< std::uint8_t >( ( ink.blue * alpha + pixel[ 0 ] * inverse ) / 255 );
	pixel[ 1 ] = static_cast< std::uint8_t >( ( ink.green * alpha + pixel[ 1 ] * inverse ) / 255 );
	pixel[ 2 ] = static_cast< std::uint8_t >( ( ink.red * alpha + pixel[ 2 ] * inverse ) / 255 );
	pixel[ 3 ] = static_cast< std::uint8_t >( ( alpha * 255 + pixel[ 3 ] * inverse ) / 255 );
}

static auto paint_segment( std::uint8_t* pixels, const int width, const int height, const float ax, const float ay, const float bx, const float by, const float radius, const ink_t& ink ) -> void
{
	const auto dx = bx - ax;
	const auto dy = by - ay;

	const auto span = dx * dx + dy * dy;
	if ( span < 1.f || radius < 0.5f )
		return;

	const auto left	  = std::clamp( static_cast< int >( std::floor( std::min( ax, bx ) - radius ) ), 0, width - 1 );
	const auto right  = std::clamp( static_cast< int >( std::ceil( std::max( ax, bx ) + radius ) ), 0, width - 1 );
	const auto top	  = std::clamp( static_cast< int >( std::floor( std::min( ay, by ) - radius ) ), 0, height - 1 );
	const auto bottom = std::clamp( static_cast< int >( std::ceil( std::max( ay, by ) + radius ) ), 0, height - 1 );

	for ( auto y = top; y <= bottom; ++y )
	{
		for ( auto x = left; x <= right; ++x )
		{
			const auto px = static_cast< float >( x ) + 0.5f;
			const auto py = static_cast< float >( y ) + 0.5f;

			auto along = ( ( px - ax ) * dx + ( py - ay ) * dy ) / span;
			along	   = std::clamp( along, 0.f, 1.f );

			const auto qx		= ax + dx * along;
			const auto qy		= ay + dy * along;
			const auto distance = std::sqrt( ( px - qx ) * ( px - qx ) + ( py - qy ) * ( py - qy ) );

			blend( pixels + ( static_cast< std::size_t >( y ) * static_cast< std::size_t >( width ) + static_cast< std::size_t >( x ) ) * 4, ink, radius - distance );
		}
	}
}

static auto edge( const float ax, const float ay, const float bx, const float by, const float px, const float py ) -> float
{
	return ( px - ax ) * ( by - ay ) - ( py - ay ) * ( bx - ax );
}

static auto paint_triangle( std::uint8_t* pixels, const int width, const int height, float ax, float ay, float bx, float by, float cx, float cy, const ink_t& ink ) -> void
{
	auto area = edge( ax, ay, bx, by, cx, cy );
	if ( std::fabs( area ) < 1.f )
		return;

	if ( area < 0.f )
	{
		std::swap( bx, cx );
		std::swap( by, cy );

		area = -area;
	}

	const auto left	  = std::clamp( static_cast< int >( std::floor( std::min( ax, std::min( bx, cx ) ) ) ), 0, width - 1 );
	const auto right  = std::clamp( static_cast< int >( std::ceil( std::max( ax, std::max( bx, cx ) ) ) ), 0, width - 1 );
	const auto top	  = std::clamp( static_cast< int >( std::floor( std::min( ay, std::min( by, cy ) ) ) ), 0, height - 1 );
	const auto bottom = std::clamp( static_cast< int >( std::ceil( std::max( ay, std::max( by, cy ) ) ) ), 0, height - 1 );

	for ( auto y = top; y <= bottom; ++y )
	{
		for ( auto x = left; x <= right; ++x )
		{
			const auto px = static_cast< float >( x ) + 0.5f;
			const auto py = static_cast< float >( y ) + 0.5f;

			const auto w0 = edge( bx, by, cx, cy, px, py ) / area;
			const auto w1 = edge( cx, cy, ax, ay, px, py ) / area;
			const auto w2 = edge( ax, ay, bx, by, px, py ) / area;

			const auto inside = std::min( w0, std::min( w1, w2 ) );
			if ( inside < 0.f )
				continue;

			blend( pixels + ( static_cast< std::size_t >( y ) * static_cast< std::size_t >( width ) + static_cast< std::size_t >( x ) ) * 4, ink, 1.f );
		}
	}
}

static auto paint_arrow( std::uint8_t* pixels, const int width, const int height, const float from_x, const float from_y, const float to_x, const float to_y, const float thickness, const ink_t& ink, const bool tuck_start ) -> void
{
	const auto dx = to_x - from_x;
	const auto dy = to_y - from_y;

	const auto length = std::sqrt( dx * dx + dy * dy );
	if ( length < 4.f )
		return;

	const auto ux = dx / length;
	const auto uy = dy / length;

	auto head = thickness * 2.2f;
	if ( head > length * 0.7f )
		head = length * 0.7f;

	const auto inset = std::min( length * 0.16f, head );

	const auto start_x = tuck_start ? from_x + ux * inset : from_x;
	const auto start_y = tuck_start ? from_y + uy * inset : from_y;

	const auto tip_x = to_x - ux * inset * 0.35f;
	const auto tip_y = to_y - uy * inset * 0.35f;

	const auto neck_x = tip_x - ux * head;
	const auto neck_y = tip_y - uy * head;

	const auto wing = head * 0.62f;

	paint_segment( pixels, width, height, start_x, start_y, neck_x, neck_y, thickness * 0.5f, ink );
	paint_triangle( pixels, width, height, tip_x, tip_y, neck_x - uy * wing, neck_y + ux * wing, neck_x + uy * wing, neck_y - ux * wing, ink );
}

static auto square_center( const int width, const int height, const int file, const int rank, const bool white_at_bottom, float& x, float& y ) -> void
{
	const auto square_w = static_cast< float >( width ) / 8.f;
	const auto square_h = static_cast< float >( height ) / 8.f;
	const auto column	= white_at_bottom ? file : 7 - file;
	const auto row		= white_at_bottom ? 7 - rank : rank;

	x = ( static_cast< float >( column ) + 0.5f ) * square_w;
	y = ( static_cast< float >( row ) + 0.5f ) * square_h;
}

static auto read_uci( const std::string_view uci, int& from_file, int& from_rank, int& to_file, int& to_rank ) -> bool
{
	if ( uci.size( ) < 4 )
		return false;

	const auto from_file_ch = uci[ 0 ], from_rank_ch = uci[ 1 ], to_file_ch = uci[ 2 ], to_rank_ch = uci[ 3 ];
	if ( from_file_ch < 'a' || from_file_ch > 'h' || to_file_ch < 'a' || to_file_ch > 'h' || from_rank_ch < '1' || from_rank_ch > '8' || to_rank_ch < '1' || to_rank_ch > '8' )
		return false;

	from_file = from_file_ch - 'a';
	from_rank = from_rank_ch - '1';
	to_file	  = to_file_ch - 'a';
	to_rank	  = to_rank_ch - '1';
	return true;
}

static auto paint_uci( std::uint8_t* pixels, const int width, const int height, const std::string_view uci, const bool white_at_bottom, const float thickness, const ink_t& ink ) -> void
{
	auto from_file = 0, from_rank = 0, to_file = 0, to_rank = 0;
	if ( !read_uci( uci, from_file, from_rank, to_file, to_rank ) )
		return;

	auto from_x = 0.f, from_y = 0.f, to_x = 0.f, to_y = 0.f;
	square_center( width, height, from_file, from_rank, white_at_bottom, from_x, from_y );
	square_center( width, height, to_file, to_rank, white_at_bottom, to_x, to_y );

	const auto file_delta = std::abs( to_file - from_file );
	const auto rank_delta = std::abs( to_rank - from_rank );
	const auto knight	  = ( file_delta == 2 && rank_delta == 1 ) || ( file_delta == 1 && rank_delta == 2 );

	if ( !knight )
	{
		paint_arrow( pixels, width, height, from_x, from_y, to_x, to_y, thickness, ink, true );
		return;
	}

	const auto elbow_file = file_delta == 2 ? to_file : from_file;
	const auto elbow_rank = file_delta == 2 ? from_rank : to_rank;
	auto elbow_x = 0.f, elbow_y = 0.f;
	square_center( width, height, elbow_file, elbow_rank, white_at_bottom, elbow_x, elbow_y );

	const auto leg_x = elbow_x - from_x;
	const auto leg_y = elbow_y - from_y;
	const auto leg	 = std::sqrt( leg_x * leg_x + leg_y * leg_y );

	if ( leg < 4.f )
		return;

	const auto tuck = std::min( leg * 0.12f, thickness );
	paint_segment( pixels, width, height, from_x + leg_x / leg * tuck, from_y + leg_y / leg * tuck, elbow_x, elbow_y, thickness * 0.5f, ink );
	paint_arrow( pixels, width, height, elbow_x, elbow_y, to_x, to_y, thickness, ink, false );
}

static auto stamp_of( const lucky::analysis_t* analysis, const bool white_at_bottom, const bool show_reply, const bool ours ) -> std::uint64_t
{
	auto stamp = analysis->search;
	stamp	   = stamp * 131 + static_cast< std::uint64_t >( analysis->depth );
	stamp	   = stamp * 131 + static_cast< std::uint64_t >( analysis->line_count );
	stamp	   = stamp * 131 + static_cast< std::uint64_t >( white_at_bottom );
	stamp	   = stamp * 131 + static_cast< std::uint64_t >( show_reply );
	stamp	   = stamp * 131 + static_cast< std::uint64_t >( ours );

	const auto count = std::min( 3, std::min( analysis->line_count, static_cast< int >( analysis->moves.size( ) ) ) );

	for ( auto index = 0; index < count; ++index )
	{
		const auto& move = analysis->moves[ static_cast< std::size_t >( index ) ];
		for ( const auto ch : move.uci )
			stamp = stamp * 131 + static_cast< unsigned char >( ch );

		stamp = stamp * 131 + 1;
	}

	if ( show_reply && !analysis->moves.empty( ) )
	{
		for ( const auto ch : analysis->moves.front( ).reply )
			stamp = stamp * 131 + static_cast< unsigned char >( ch );
	}

	return stamp;
}

static auto keep_above( HWND window, HWND browser ) -> void
{
	if ( window == nullptr || browser == nullptr )
		return;

	auto higher = GetWindow( browser, GW_HWNDPREV );
	if ( higher == window )
		return;

	if ( higher != nullptr && ( GetWindowLongPtrW( higher, GWL_EXSTYLE ) & WS_EX_TOPMOST ) != 0 )
		higher = nullptr;

	SetWindowPos( window, higher == nullptr ? HWND_TOP : higher, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE );
}

static auto ink_from( const std::array< int, 4 >& color, const int opacity ) -> ink_t
{
	ink_t ink;

	ink.red	  = std::clamp( color[ 0 ], 0, 255 );
	ink.green = std::clamp( color[ 1 ], 0, 255 );
	ink.blue  = std::clamp( color[ 2 ], 0, 255 );
	ink.alpha = std::clamp( color[ 3 ], 0, 255 ) * std::clamp( opacity, 0, 100 ) / 100;

	return ink;
}

static auto ink_for( const lucky::settings_t& settings, const int index ) -> ink_t
{
	if ( index <= 0 )
		return ink_from( settings.color_green, settings.arrow_opacity );

	if ( index == 1 )
		return ink_from( settings.color_yellow, settings.arrow_opacity );

	return ink_from( settings.color_orange, settings.arrow_opacity );
}

auto CALLBACK lucky::arrows_t::procedure( HWND window, UINT message, WPARAM wparam, LPARAM lparam ) -> LRESULT
{
	return message == WM_MOUSEACTIVATE ? MA_NOACTIVATE : DefWindowProcW( window, message, wparam, lparam );
}

auto lucky::arrows_t::create( void* instance ) -> bool
{
	destroy( );

	WNDCLASSEXW window_class { };
	window_class.cbSize		   = sizeof( window_class );
	window_class.lpfnWndProc   = procedure;
	window_class.hInstance	   = static_cast< HINSTANCE >( instance );
	window_class.lpszClassName = L"luck_arrows";
	window_class.hCursor	   = LoadCursorW( nullptr, IDC_ARROW );

	if ( RegisterClassExW( &window_class ) == 0 && GetLastError( ) != ERROR_CLASS_ALREADY_EXISTS )
		return false;

	window = CreateWindowExW( WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"luck_arrows", L"", WS_POPUP, 0, 0, 8, 8, nullptr, nullptr, static_cast< HINSTANCE >( instance ), nullptr );
	return window != nullptr;
}

auto lucky::arrows_t::hide( ) -> void
{
	placed = false;

	if ( window == nullptr || !visible )
		return;

	ShowWindow( window, SW_HIDE );
	visible = false;
}

auto lucky::arrows_t::destroy( ) -> void
{
	hide( );

	if ( bitmap != nullptr )
	{
		DeleteObject( bitmap );
		bitmap = nullptr;
		bits   = nullptr;
	}

	if ( window != nullptr )
	{
		DestroyWindow( window );
		window = nullptr;
	}

	image_w = 0;
	image_h = 0;
}

auto lucky::arrows_t::ensure( const int width, const int height ) -> bool
{
	if ( width < 8 || height < 8 )
		return false;

	if ( bitmap != nullptr && image_w == width && image_h == height )
		return bits != nullptr;

	if ( bitmap != nullptr )
	{
		DeleteObject( bitmap );
		bitmap = nullptr;
		bits   = nullptr;
	}

	BITMAPINFO info { };
	info.bmiHeader.biSize		 = sizeof( BITMAPINFOHEADER );
	info.bmiHeader.biWidth		 = width;
	info.bmiHeader.biHeight		 = -height;
	info.bmiHeader.biPlanes		 = 1;
	info.bmiHeader.biBitCount	 = 32;
	info.bmiHeader.biCompression = BI_RGB;

	const auto screen = GetDC( nullptr );
	bitmap			  = CreateDIBSection( screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0 );

	ReleaseDC( nullptr, screen );

	image_w = width;
	image_h = height;

	return bitmap != nullptr && bits != nullptr;
}

auto lucky::arrows_t::paint( const analysis_t* analysis, const bool white_at_bottom, const bool show_reply, const bool ours, const settings_t& settings ) -> void
{
	if ( bits == nullptr || analysis == nullptr )
		return;

	std::memset( bits, 0, static_cast< std::size_t >( image_w ) * static_cast< std::size_t >( image_h ) * 4 );

	const auto count	 = std::min( 3, std::min( analysis->line_count, static_cast< int >( analysis->moves.size( ) ) ) );
	const auto thickness = std::max( 3.f, std::min( static_cast< float >( image_w ), static_cast< float >( image_h ) ) / 8.f * 0.14f );
	auto* pixels		 = static_cast< std::uint8_t* >( bits );

	if ( show_reply && !analysis->moves.empty( ) )
	{
		const auto& other = ours ? analysis->moves.front( ).reply : analysis->moves.front( ).uci;

		if ( !other.empty( ) )
			paint_uci( pixels, image_w, image_h, other, white_at_bottom, thickness, ink_from( settings.color_blue, settings.arrow_opacity ) );
	}

	for ( auto index = count - 1; index >= 0; --index )
	{
		const auto& move = analysis->moves[ static_cast< std::size_t >( index ) ];
		const auto uci	 = player_uci( move, ours );
		if ( uci.empty( ) )
			continue;

		paint_uci( pixels, image_w, image_h, uci, white_at_bottom, thickness, ink_for( settings, index ) );
	}
}

auto lucky::arrows_t::present( const bool show, void* above, const int x, const int y, const int width, const int height, const analysis_t* analysis, const bool white_at_bottom, const bool show_reply, const bool ours ) -> void
{
	if ( window == nullptr || !show || above == nullptr || analysis == nullptr || analysis->line_count <= 0 || !ensure( width, height ) )
	{
		hide( );
		return;
	}

	const auto colors	   = lucky::config_t::instance( ).get( );
	auto stamp			   = stamp_of( analysis, white_at_bottom, show_reply, ours );
	stamp				   = stamp * 131 + static_cast< std::uint64_t >( colors.color_green[ 0 ] + colors.color_yellow[ 0 ] * 3 + colors.color_orange[ 0 ] * 5 + colors.color_blue[ 0 ] * 7 );
	stamp				   = stamp * 131 + static_cast< std::uint64_t >( colors.color_green[ 1 ] + colors.color_blue[ 3 ] + colors.arrow_opacity );
	const auto pixels_same = placed && placed_w == width && placed_h == height && drawn == stamp && drawn_white == white_at_bottom && drawn_reply == show_reply;
	const auto place_same  = pixels_same && placed_x == x && placed_y == y;

	if ( !pixels_same )
	{
		paint( analysis, white_at_bottom, show_reply, ours, colors );

		const auto screen	= GetDC( nullptr );
		const auto memory	= CreateCompatibleDC( screen );
		const auto previous = SelectObject( memory, bitmap );

		BLENDFUNCTION blend { };
		blend.BlendOp			  = AC_SRC_OVER;
		blend.SourceConstantAlpha = 255;
		blend.AlphaFormat		  = AC_SRC_ALPHA;

		POINT origin { x, y };
		SIZE extent { width, height };
		POINT source { 0, 0 };
		UpdateLayeredWindow( window, screen, &origin, &extent, memory, &source, 0, &blend, ULW_ALPHA );

		SelectObject( memory, previous );

		DeleteDC( memory );
		ReleaseDC( nullptr, screen );

		drawn		= stamp;
		drawn_white = white_at_bottom;
		drawn_reply = show_reply;
		placed_x	= x;
		placed_y	= y;
		placed_w	= width;
		placed_h	= height;
		placed		= true;
	}
	else if ( !place_same )
	{
		SetWindowPos( window, HWND_TOP, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE );
		placed_x = x;
		placed_y = y;
	}

	if ( !visible )
	{
		ShowWindow( window, SW_SHOWNOACTIVATE );
		visible = true;
	}

	keep_above( window, static_cast< HWND >( above ) );
}
