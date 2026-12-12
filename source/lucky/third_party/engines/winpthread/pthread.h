#pragma once

#include <stddef.h>

typedef void* pthread_t;

typedef struct pthread_mutex_t
{
	void* impl;
} pthread_mutex_t;

typedef struct pthread_cond_t
{
	void* impl;
} pthread_cond_t;

typedef struct pthread_attr_t
{
	size_t stack;
} pthread_attr_t;

int pthread_mutex_init( pthread_mutex_t* mutex, const void* attr );
int pthread_mutex_destroy( pthread_mutex_t* mutex );
int pthread_mutex_lock( pthread_mutex_t* mutex );
int pthread_mutex_unlock( pthread_mutex_t* mutex );

int pthread_cond_init( pthread_cond_t* cond, const void* attr );
int pthread_cond_destroy( pthread_cond_t* cond );
int pthread_cond_signal( pthread_cond_t* cond );
int pthread_cond_wait( pthread_cond_t* cond, pthread_mutex_t* mutex );

int pthread_attr_init( pthread_attr_t* attr );
int pthread_attr_destroy( pthread_attr_t* attr );
int pthread_attr_setstacksize( pthread_attr_t* attr, size_t stack );

int pthread_create( pthread_t* thread, const pthread_attr_t* attr, void* ( *start )( void* ), void* arg );
int pthread_join( pthread_t thread, void** result );
