#pragma once

#include <sdk/engine/engine.hxx>
#include <utils/config/config.hxx>

#include <string>

namespace lucky
{
	struct actions_t
	{
		bool select_board	 = false;
		bool browse_engine	 = false;
		bool learn			 = false;
		bool resync			 = false;
		bool suggest		 = false;
		bool options_changed = false;
		bool path_changed	 = false;
		bool topmost_changed = false;
		bool save			 = false;
	};

	struct view_t
	{
		settings_t* config = nullptr;

		const analysis_t* live	= nullptr;
		const analysis_t* shown = nullptr;

		std::string note;
		std::string fen;
		std::string suggest;

		float confidence = 0.f;

		bool stable			 = false;
		bool synced			 = false;
		bool templates_ready = false;
		bool final_only		 = false;

		void* preview	   = nullptr;
		int preview_width  = 0;
		int preview_height = 0;

		char* engine_path	 = nullptr;
		int engine_path_size = 0;
	};

	inline auto analysis_current( const view_t& view, const analysis_t* item ) -> bool
	{
		return item != nullptr && item->line_count > 0 && ( view.fen.empty( ) || item->fen == view.fen );
	}

	inline auto shown_analysis( const view_t& view ) -> const analysis_t*
	{
		if ( view.final_only )
		{
			if ( analysis_current( view, view.shown ) )
				return view.shown;

			return nullptr;
		}

		if ( analysis_current( view, view.live ) )
			return view.live;

		if ( analysis_current( view, view.shown ) )
			return view.shown;

		return nullptr;
	}

	auto draw_moves( const view_t& view ) -> void;
	auto draw_settings( view_t& view, actions_t& actions ) -> void;

	auto draw( view_t& view, actions_t& actions ) -> void;
}
