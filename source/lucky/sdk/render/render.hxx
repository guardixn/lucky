#pragma once

#include <utils/singleton/singleton.hxx>

#include <Windows.h>
#include <d3d11.h>

#include <atomic>
#include <cstdint>

namespace lucky
{
	class renderer_t : public singleton_t< renderer_t >
	{
	public:
		auto create( void* instance, bool topmost ) -> bool;
		auto destroy( ) -> void;

		auto hwnd( ) const -> void*;

		auto begin_frame( ) -> bool;
		auto drawing( ) const -> bool;
		auto end_frame( ) -> void;

		auto set_topmost( bool topmost ) -> void;
		auto set_shown( bool next ) -> void;

		auto shown( ) const -> bool;
		auto covers( int x, int y, int width, int height ) const -> bool;

		auto update_preview( const std::uint8_t* bgra, int width, int height ) -> void;

		auto preview( ) const -> void*;
		auto preview_width( ) const -> int;
		auto preview_height( ) const -> int;

	private:
		static auto CALLBACK procedure( HWND window, UINT message, WPARAM wparam, LPARAM lparam ) -> LRESULT;

		auto resize( UINT width, UINT height ) -> void;
		auto release_preview( ) -> void;

		HWND window = nullptr;

		ID3D11Device* device				   = nullptr;
		ID3D11DeviceContext* context		   = nullptr;
		IDXGISwapChain* swap				   = nullptr;
		ID3D11RenderTargetView* target		   = nullptr;
		ID3D11Texture2D* preview_texture	   = nullptr;
		ID3D11ShaderResourceView* preview_view = nullptr;

		int shot_w = 0;
		int shot_h = 0;

		std::atomic< bool > visible { true };

		bool running	= true;
		bool frame_open = false;
	};
}
