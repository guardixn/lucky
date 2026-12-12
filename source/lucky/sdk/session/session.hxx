#pragma once

#include <utils/singleton/singleton.hxx>

namespace lucky
{
	class session_t : public singleton_t< session_t >
	{
	public:
		auto run( void* instance ) -> int;
	};
}
