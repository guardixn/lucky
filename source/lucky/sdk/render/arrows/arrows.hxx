#pragma once

#include <utils/singleton/singleton.hxx>

#include <sdk/engine/engine.hxx>

#include <Windows.h>

#include <cstdint>

namespace lucky
{
	class arrows_t : public singleton_t< arrows_t >
	{
	public:
		auto create( void* instance ) -> bool;
		auto destroy( ) -> void;

		auto present( bool show, void* above, int x, int y, int width, int height, const analysis_t* analysis, bool white_at_bottom, bool show_reply, bool ours ) -> void;

	private:
		static auto CALLBACK procedure( HWND window, UINT message, WPARAM wparam, LPARAM lparam ) -> LRESULT;

		auto ensure( int width, int height ) -> bool;
		auto paint( const analysis_t* analysis, bool white_at_bottom, bool show_reply, bool ours, const settings_t& settings ) -> void;

		auto hide( ) -> void;

		HWND window = nullptr;

		HBITMAP bitmap = nullptr;
		void* bits	   = nullptr;

		int image_w = 0;
		int image_h = 0;

		bool visible = false;
		bool placed	 = false;

		int placed_x = 0;
		int placed_y = 0;
		int placed_w = 0;
		int placed_h = 0;

		std::uint64_t drawn = 0;
		bool drawn_white	= true;
		bool drawn_reply	= false;
	};
}
