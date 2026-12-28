#ifndef CAPTHREAD_H
#define CAPTHREAD_H

/* dethrace-wide, for the recording only: threads, the same way on every system. */

#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#endif

#ifdef _WIN32
typedef CRITICAL_SECTION tMutex;
typedef CONDITION_VARIABLE tCond;
typedef HANDLE tThread;
#define MUTEX_INIT(m) InitializeCriticalSection(m)
#define MUTEX_LOCK(m) EnterCriticalSection(m)
#define MUTEX_UNLOCK(m) LeaveCriticalSection(m)
#define COND_INIT(c) InitializeConditionVariable(c)
#define COND_WAIT(c, m) SleepConditionVariableCS(c, m, INFINITE)
#define COND_SIGNAL(c) WakeConditionVariable(c)
#else
typedef pthread_mutex_t tMutex;
typedef pthread_cond_t tCond;
typedef pthread_t tThread;
#define MUTEX_INIT(m) pthread_mutex_init(m, NULL)
#define MUTEX_LOCK(m) pthread_mutex_lock(m)
#define MUTEX_UNLOCK(m) pthread_mutex_unlock(m)
#define COND_INIT(c) pthread_cond_init(c, NULL)
#define COND_WAIT(c, m) pthread_cond_wait(c, m)
#define COND_SIGNAL(c) pthread_cond_signal(c)
#endif

#endif
