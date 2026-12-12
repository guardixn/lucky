#include "render.hxx"

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include <dwmapi.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler( HWND window, UINT message, WPARAM wparam, LPARAM lparam );

auto CALLBACK lucky::renderer_t::procedure( HWND window, UINT message, WPARAM wparam, LPARAM lparam ) -> LRESULT
{
	if ( ImGui_ImplWin32_WndProcHandler( window, message, wparam, lparam ) != 0 )
		return 1;

	auto* self = reinterpret_cast< renderer_t* >( GetWindowLongPtrW( window, GWLP_USERDATA ) );

	switch ( message )
	{
	case WM_SIZE:
		if ( self != nullptr && self->device != nullptr && wparam != SIZE_MINIMIZED )
			self->resize( LOWORD( lparam ), HIWORD( lparam ) );
		return 0;
	case WM_DESTROY:
		if ( self != nullptr )
			self->running = false;
		PostQuitMessage( 0 );
		return 0;
	default:
		break;
	}

	return DefWindowProcW( window, message, wparam, lparam );
}

auto lucky::renderer_t::resize( const UINT width, const UINT height ) -> void
{
	if ( swap == nullptr || width == 0 || height == 0 )
		return;

	if ( target != nullptr )
	{
		target->Release( );
		target = nullptr;
	}

	context->OMSetRenderTargets( 0, nullptr, nullptr );
	swap->ResizeBuffers( 0, width, height, DXGI_FORMAT_UNKNOWN, 0 );

	ID3D11Texture2D* back = nullptr;
	swap->GetBuffer( 0, IID_PPV_ARGS( &back ) );

	if ( back != nullptr )
	{
		device->CreateRenderTargetView( back, nullptr, &target );
		back->Release( );
	}
}

auto lucky::renderer_t::release_preview( ) -> void
{
	if ( preview_view != nullptr )
	{
		preview_view->Release( );
		preview_view = nullptr;
	}

	if ( preview_texture != nullptr )
	{
		preview_texture->Release( );
		preview_texture = nullptr;
	}

	shot_w = 0;
	shot_h = 0;
}

auto lucky::renderer_t::create( void* instance, const bool topmost ) -> bool
{
	destroy( );

	running	   = true;
	frame_open = false;
	visible.store( true );

	WNDCLASSEXW window_class { };
	window_class.cbSize		   = sizeof( window_class );
	window_class.style		   = CS_CLASSDC;
	window_class.lpfnWndProc   = procedure;
	window_class.hInstance	   = static_cast< HINSTANCE >( instance );
	window_class.lpszClassName = L"luck";
	window_class.hCursor	   = LoadCursorW( nullptr, IDC_ARROW );
	RegisterClassExW( &window_class );

	window = CreateWindowExW( topmost ? WS_EX_TOPMOST : 0, L"luck", L" ", WS_OVERLAPPEDWINDOW, 80, 80, 640, 720, nullptr, nullptr, static_cast< HINSTANCE >( instance ), nullptr );
	if ( window == nullptr )
	{
		destroy( );
		return false;
	}

	SetWindowLongPtrW( window, GWLP_USERDATA, reinterpret_cast< LONG_PTR >( this ) );

	DXGI_SWAP_CHAIN_DESC description { };
	description.BufferCount		  = 2;
	description.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	description.BufferUsage		  = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	description.OutputWindow	  = window;
	description.SampleDesc.Count  = 1;
	description.Windowed		  = TRUE;
	description.SwapEffect		  = DXGI_SWAP_EFFECT_DISCARD;

	const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
	auto chosen						 = D3D_FEATURE_LEVEL_11_0;

	if ( FAILED( D3D11CreateDeviceAndSwapChain( nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &description, &swap, &device, &chosen, &context ) ) )
	{
		destroy( );
		return false;
	}

	resize( 1180, 840 );
	ShowWindow( window, SW_SHOWDEFAULT );
	UpdateWindow( window );

	IMGUI_CHECKVERSION( );
	ImGui::CreateContext( );
	ImGui::StyleColorsDark( );
	ImGui::GetIO( ).IniFilename = nullptr;
	ImGui_ImplWin32_Init( window );
	ImGui_ImplDX11_Init( device, context );
	return true;
}

auto lucky::renderer_t::destroy( ) -> void
{
	if ( window == nullptr && device == nullptr )
		return;

	if ( device != nullptr )
	{
		ImGui_ImplDX11_Shutdown( );
		ImGui_ImplWin32_Shutdown( );
		ImGui::DestroyContext( );
	}

	release_preview( );

	if ( target != nullptr )
		target->Release( );
	if ( swap != nullptr )
		swap->Release( );
	if ( context != nullptr )
		context->Release( );
	if ( device != nullptr )
		device->Release( );
	if ( window != nullptr )
		DestroyWindow( window );

	window			= nullptr;
	device			= nullptr;
	context			= nullptr;
	swap			= nullptr;
	target			= nullptr;
	preview_texture = nullptr;
	preview_view	= nullptr;
	shot_w			= 0;
	shot_h			= 0;
	frame_open		= false;
}

auto lucky::renderer_t::hwnd( ) const -> void*
{
	return window;
}

auto lucky::renderer_t::begin_frame( ) -> bool
{
	if ( window == nullptr )
		return false;

	MSG message;

	while ( PeekMessageW( &message, nullptr, 0, 0, PM_REMOVE ) != 0 )
	{
		TranslateMessage( &message );
		DispatchMessageW( &message );

		if ( message.message == WM_QUIT )
			running = false;
	}

	frame_open = false;

	if ( !running )
		return false;

	if ( target == nullptr || !visible.load( ) )
		return true;

	ImGui_ImplDX11_NewFrame( );
	ImGui_ImplWin32_NewFrame( );
	ImGui::NewFrame( );
	frame_open = true;
	return true;
}

auto lucky::renderer_t::drawing( ) const -> bool
{
	return frame_open;
}

auto lucky::renderer_t::end_frame( ) -> void
{
	if ( target == nullptr )
		return;

	ImGui::Render( );
	const float clear[ 4 ] = { 0.10f, 0.11f, 0.12f, 1.f };
	context->OMSetRenderTargets( 1, &target, nullptr );
	context->ClearRenderTargetView( target, clear );
	ImGui_ImplDX11_RenderDrawData( ImGui::GetDrawData( ) );
	swap->Present( 1, 0 );
}

auto lucky::renderer_t::set_topmost( const bool topmost ) -> void
{
	if ( window == nullptr )
		return;

	SetWindowPos( window, topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE );
}

auto lucky::renderer_t::set_shown( const bool next ) -> void
{
	visible.store( next );

	if ( window == nullptr )
		return;

	ShowWindow( window, next ? SW_SHOW : SW_HIDE );

	if ( next )
		SetForegroundWindow( window );
}

auto lucky::renderer_t::shown( ) const -> bool
{
	return visible.load( );
}

auto lucky::renderer_t::covers( const int x, const int y, const int width, const int height ) const -> bool
{
	if ( window == nullptr || !visible.load( ) || width <= 0 || height <= 0 )
		return false;

	if ( IsWindowVisible( window ) == FALSE )
		return false;

	RECT area { };

	if ( FAILED( DwmGetWindowAttribute( window, DWMWA_EXTENDED_FRAME_BOUNDS, &area, sizeof( area ) ) ) && GetWindowRect( window, &area ) == FALSE )
		return false;

	const RECT board { x, y, x + width, y + height };
	RECT hit { };
	return IntersectRect( &hit, &area, &board ) != FALSE;
}

auto lucky::renderer_t::update_preview( const std::uint8_t* bgra, const int width, const int height ) -> void
{
	if ( device == nullptr || bgra == nullptr || width <= 0 || height <= 0 )
		return;

	if ( preview_texture == nullptr || shot_w != width || shot_h != height )
	{
		release_preview( );
		D3D11_TEXTURE2D_DESC description { };
		description.Width			 = static_cast< UINT >( width );
		description.Height			 = static_cast< UINT >( height );
		description.MipLevels		 = 1;
		description.ArraySize		 = 1;
		description.Format			 = DXGI_FORMAT_B8G8R8A8_UNORM;
		description.SampleDesc.Count = 1;
		description.Usage			 = D3D11_USAGE_DEFAULT;
		description.BindFlags		 = D3D11_BIND_SHADER_RESOURCE;

		if ( FAILED( device->CreateTexture2D( &description, nullptr, &preview_texture ) ) )
			return;

		D3D11_SHADER_RESOURCE_VIEW_DESC view { };
		view.Format				 = description.Format;
		view.ViewDimension		 = D3D11_SRV_DIMENSION_TEXTURE2D;
		view.Texture2D.MipLevels = 1;

		if ( FAILED( device->CreateShaderResourceView( preview_texture, &view, &preview_view ) ) )
		{
			release_preview( );
			return;
		}

		shot_w = width;
		shot_h = height;
	}

	context->UpdateSubresource( preview_texture, 0, nullptr, bgra, static_cast< UINT >( width * 4 ), 0 );
}

auto lucky::renderer_t::preview( ) const -> void*
{
	return preview_view;
}

auto lucky::renderer_t::preview_width( ) const -> int
{
	return shot_w;
}

auto lucky::renderer_t::preview_height( ) const -> int
{
	return shot_h;
}
