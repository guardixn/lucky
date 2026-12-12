#include "region.hxx"

#include <Windows.h>
#include <dwmapi.h>
#include <windowsx.h>

#include <algorithm>

struct bounds_t
{
	bool done	= false;
	bool have	= false;
	bool quit	= false;
	HWND window = nullptr;
	HFONT font	= nullptr;
};

static bounds_t* active = nullptr;

static auto CALLBACK procedure( HWND window, UINT message, WPARAM wparam, LPARAM lparam ) -> LRESULT
{
	auto* bounds = active;

	switch ( message )
	{
	case WM_NCHITTEST:
	{
		POINT cursor { GET_X_LPARAM( lparam ), GET_Y_LPARAM( lparam ) };

		RECT area { };
		GetWindowRect( window, &area );

		const auto edge	  = 14;
		const auto left	  = cursor.x < area.left + edge;
		const auto right  = cursor.x >= area.right - edge;
		const auto top	  = cursor.y < area.top + edge;
		const auto bottom = cursor.y >= area.bottom - edge;

		if ( top && left )
			return HTTOPLEFT;

		if ( top && right )
			return HTTOPRIGHT;

		if ( bottom && left )
			return HTBOTTOMLEFT;

		if ( bottom && right )
			return HTBOTTOMRIGHT;

		if ( left )
			return HTLEFT;

		if ( right )
			return HTRIGHT;

		if ( top )
			return HTTOP;

		if ( bottom )
			return HTBOTTOM;

		return HTCAPTION;
	}

	case WM_GETMINMAXINFO:
	{
		auto* info			   = reinterpret_cast< MINMAXINFO* >( lparam );
		info->ptMinTrackSize.x = 64;
		info->ptMinTrackSize.y = 64;
		return 0;
	}

	case WM_SIZE:
		InvalidateRect( window, nullptr, FALSE );
		return 0;

	case WM_CLOSE:
		if ( bounds != nullptr )
		{
			bounds->have = false;
			bounds->done = true;
		}

		return 0;

	case WM_KEYDOWN:
		if ( bounds != nullptr && ( wparam == VK_RETURN || wparam == VK_HOME ) )
		{
			bounds->have = true;
			bounds->done = true;
		}
		else if ( bounds != nullptr && wparam == VK_ESCAPE )
		{
			bounds->have = false;
			bounds->done = true;
		}

		return 0;

	case WM_PAINT:
	{
		PAINTSTRUCT paint { };
		auto context = BeginPaint( window, &paint );

		RECT client { };
		GetClientRect( window, &client );

		auto fill = CreateSolidBrush( RGB( 16, 24, 20 ) );
		FillRect( context, &client, fill );
		DeleteObject( fill );

		auto pen			= CreatePen( PS_SOLID, 6, RGB( 80, 220, 120 ) );
		auto previous_pen	= SelectObject( context, pen );
		auto previous_brush = SelectObject( context, GetStockObject( HOLLOW_BRUSH ) );

		Rectangle( context, client.left + 1, client.top + 1, client.right - 1, client.bottom - 1 );

		SelectObject( context, previous_pen );
		SelectObject( context, previous_brush );
		DeleteObject( pen );

		SetBkMode( context, TRANSPARENT );
		SetTextColor( context, RGB( 236, 246, 240 ) );

		HGDIOBJ previous_font = nullptr;
		if ( bounds != nullptr && bounds->font != nullptr )
			previous_font = SelectObject( context, bounds->font );

		RECT outer { };
		if ( FAILED( DwmGetWindowAttribute( window, DWMWA_EXTENDED_FRAME_BOUNDS, &outer, sizeof( outer ) ) ) )
			GetWindowRect( window, &outer );

		wchar_t text[ 192 ] { };
		swprintf_s( text, L"%d x %d\nDrag to move. Edges resize.\nEnter saves the board. Escape cancels.", outer.right - outer.left, outer.bottom - outer.top );

		auto text_rect = client;
		text_rect.top += 18;
		DrawTextW( context, text, -1, &text_rect, DT_CENTER | DT_NOPREFIX );

		if ( previous_font != nullptr )
			SelectObject( context, previous_font );

		EndPaint( window, &paint );
		return 0;
	}

	default:
		break;
	}

	return DefWindowProcW( window, message, wparam, lparam );
}

static auto fallback_rect( ) -> lucky::rect_t
{
	lucky::rect_t rect { 200, 200, 520, 520 };

	POINT cursor { };
	if ( GetCursorPos( &cursor ) == FALSE )
		return rect;

	const auto monitor = MonitorFromPoint( cursor, MONITOR_DEFAULTTONEAREST );
	MONITORINFO info { };
	info.cbSize = sizeof( info );

	if ( GetMonitorInfoW( monitor, &info ) == FALSE )
		return rect;

	const auto width  = info.rcWork.right - info.rcWork.left;
	const auto height = info.rcWork.bottom - info.rcWork.top;
	auto side		  = std::min( width, height ) * 6 / 10;

	if ( side < 240 )
		side = 240;

	rect.width	= side;
	rect.height = side;

	rect.x = info.rcWork.left + ( width - side ) / 2;
	rect.y = info.rcWork.top + ( height - side ) / 2;

	return rect;
}

static auto window_rect( HWND window ) -> lucky::rect_t
{
	RECT area { };

	if ( FAILED( DwmGetWindowAttribute( window, DWMWA_EXTENDED_FRAME_BOUNDS, &area, sizeof( area ) ) ) )
		GetWindowRect( window, &area );

	return lucky::rect_t { area.left, area.top, area.right - area.left, area.bottom - area.top };
}

static auto key_hit( const int key, bool& down ) -> bool
{
	const auto now = ( GetAsyncKeyState( key ) & 0x8000 ) != 0;
	const auto hit = now && !down;
	down		   = now;
	return hit;
}

auto lucky::place_bounds( void* instance, const rect_t current ) -> std::optional< rect_t >
{
	WNDCLASSEXW window_class { };
	window_class.cbSize		   = sizeof( window_class );
	window_class.lpfnWndProc   = procedure;
	window_class.hInstance	   = static_cast< HINSTANCE >( instance );
	window_class.lpszClassName = L"luck_bounds";
	window_class.hCursor	   = LoadCursorW( nullptr, IDC_ARROW );

	RegisterClassExW( &window_class );

	const auto seeded = ( current.width >= 64 && current.height >= 64 ) ? current : fallback_rect( );

	bounds_t bounds;
	bounds.font	  = CreateFontW( 18, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI" );
	active		  = &bounds;
	bounds.window = CreateWindowExW( WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED, L"luck_bounds", L"board", WS_POPUP | WS_THICKFRAME, seeded.x, seeded.y, seeded.width, seeded.height, nullptr, nullptr, static_cast< HINSTANCE >( instance ), nullptr );

	if ( bounds.window == nullptr )
	{
		if ( bounds.font != nullptr )
			DeleteObject( bounds.font );

		active = nullptr;
		return std::nullopt;
	}

	SetLayeredWindowAttributes( bounds.window, 0, 180, LWA_ALPHA );

	ShowWindow( bounds.window, SW_SHOW );
	UpdateWindow( bounds.window );

	auto enter_down	 = ( GetAsyncKeyState( VK_RETURN ) & 0x8000 ) != 0;
	auto escape_down = ( GetAsyncKeyState( VK_ESCAPE ) & 0x8000 ) != 0;
	auto home_down	 = ( GetAsyncKeyState( VK_HOME ) & 0x8000 ) != 0;

	while ( !bounds.done )
	{
		MSG message { };

		while ( PeekMessageW( &message, nullptr, 0, 0, PM_REMOVE ) != 0 )
		{
			if ( message.message == WM_QUIT )
			{
				bounds.have = false;
				bounds.done = true;
				bounds.quit = true;
				break;
			}

			TranslateMessage( &message );
			DispatchMessageW( &message );
		}

		if ( !bounds.done && ( key_hit( VK_RETURN, enter_down ) || key_hit( VK_HOME, home_down ) ) )
		{
			bounds.have = true;
			bounds.done = true;
		}
		else if ( !bounds.done && key_hit( VK_ESCAPE, escape_down ) )
		{
			bounds.have = false;
			bounds.done = true;
		}

		if ( !bounds.done )
		{
			SetWindowPos( bounds.window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE );
			Sleep( 10 );
		}
	}

	rect_t rect { };
	const auto accepted = bounds.have && bounds.window != nullptr;
	if ( accepted )
		rect = window_rect( bounds.window );

	if ( bounds.window != nullptr )
		DestroyWindow( bounds.window );

	if ( bounds.font != nullptr )
		DeleteObject( bounds.font );

	active = nullptr;

	if ( bounds.quit )
		PostQuitMessage( 0 );

	if ( !accepted || rect.width < 64 || rect.height < 64 )
		return std::nullopt;

	return rect;
}
