#define WIN32_LEAN_AND_MEAN
#include "pthread.h"

#include <process.h>
#include <stdlib.h>
#include <windows.h>

struct mutex_impl
{
	CRITICAL_SECTION cs;
};

struct cond_impl
{
	CONDITION_VARIABLE cv;
};

struct start_pack
{
	void* ( *fn )( void* );
	void* arg;
};

static unsigned __stdcall thread_main( void* param )
{
	struct start_pack* pack = param;
	void* ( *fn )( void* )	= pack->fn;
	void* arg				= pack->arg;
	free( pack );
	fn( arg );
	return 0;
}

int pthread_mutex_init( pthread_mutex_t* mutex, const void* attr )
{
	struct mutex_impl* impl;

	( void )attr;
	impl = calloc( 1, sizeof( *impl ) );

	if ( impl == NULL )
		return 1;

	InitializeCriticalSection( &impl->cs );
	mutex->impl = impl;
	return 0;
}

int pthread_mutex_destroy( pthread_mutex_t* mutex )
{
	struct mutex_impl* impl = mutex->impl;

	if ( impl == NULL )
		return 0;

	DeleteCriticalSection( &impl->cs );
	free( impl );
	mutex->impl = NULL;
	return 0;
}

int pthread_mutex_lock( pthread_mutex_t* mutex )
{
	EnterCriticalSection( &( ( struct mutex_impl* )mutex->impl )->cs );
	return 0;
}

int pthread_mutex_unlock( pthread_mutex_t* mutex )
{
	LeaveCriticalSection( &( ( struct mutex_impl* )mutex->impl )->cs );
	return 0;
}

int pthread_cond_init( pthread_cond_t* cond, const void* attr )
{
	struct cond_impl* impl;

	( void )attr;
	impl = calloc( 1, sizeof( *impl ) );

	if ( impl == NULL )
		return 1;

	InitializeConditionVariable( &impl->cv );
	cond->impl = impl;
	return 0;
}

int pthread_cond_destroy( pthread_cond_t* cond )
{
	free( cond->impl );
	cond->impl = NULL;
	return 0;
}

int pthread_cond_signal( pthread_cond_t* cond )
{
	WakeConditionVariable( &( ( struct cond_impl* )cond->impl )->cv );
	return 0;
}

int pthread_cond_wait( pthread_cond_t* cond, pthread_mutex_t* mutex )
{
	SleepConditionVariableCS( &( ( struct cond_impl* )cond->impl )->cv, &( ( struct mutex_impl* )mutex->impl )->cs, INFINITE );
	return 0;
}

int pthread_attr_init( pthread_attr_t* attr )
{
	attr->stack = 0;
	return 0;
}

int pthread_attr_destroy( pthread_attr_t* attr )
{
	( void )attr;
	return 0;
}

int pthread_attr_setstacksize( pthread_attr_t* attr, size_t stack )
{
	attr->stack = stack;
	return 0;
}

int pthread_create( pthread_t* thread, const pthread_attr_t* attr, void* ( *start )( void* ), void* arg )
{
	struct start_pack* pack = calloc( 1, sizeof( *pack ) );
	unsigned stack			= 0;
	uintptr_t handle;

	if ( pack == NULL )
		return 1;

	pack->fn  = start;
	pack->arg = arg;

	if ( attr != NULL && attr->stack > 0 )
		stack = ( unsigned )attr->stack;

	handle = _beginthreadex( NULL, stack, thread_main, pack, 0, NULL );

	if ( handle == 0 )
	{
		free( pack );
		return 1;
	}

	*thread = ( pthread_t )handle;
	return 0;
}

int pthread_join( pthread_t thread, void** result )
{
	( void )result;
	WaitForSingleObject( ( HANDLE )thread, INFINITE );
	CloseHandle( ( HANDLE )thread );
	return 0;
}
