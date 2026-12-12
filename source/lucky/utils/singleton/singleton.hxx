#pragma once

#include <type_traits>

template < typename type_t >
class singleton_t
{
public:
	[[nodiscard]]
	static auto instance( ) noexcept( std::is_nothrow_default_constructible_v< type_t > ) -> type_t&
	{
		static type_t instance;
		return instance;
	}

	singleton_t( const singleton_t& )			 = delete;
	singleton_t& operator=( const singleton_t& ) = delete;

	singleton_t( singleton_t&& )			= delete;
	singleton_t& operator=( singleton_t&& ) = delete;

protected:
	constexpr singleton_t( ) noexcept = default;
	~singleton_t( )					  = default;
};
