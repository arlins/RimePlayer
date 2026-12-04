/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file implements a faster mutex.
 *******************************************************************/

#pragma once
#include <mutex>
#include "rm_macros.h"

#if defined(RM_OS_WIN)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(RM_OS_DARWIN)
#include <os/lock.h>
#include <pthread.h>
#endif


NAMESPACE_RIME_BEGIN

// ======================
// Mutex
// ======================
using Mutex = std::mutex;

// ======================
// FastMutex
// ======================
class FastMutex {
	RM_DISABLE_COPY(FastMutex);
	RM_DISABLE_MOVE(FastMutex);

public:
	explicit FastMutex(unsigned int spin_count = 2000) noexcept;
	~FastMutex() noexcept;

	void lock() noexcept;
	void unlock() noexcept;
	bool try_lock() noexcept;

private:
#if defined(RM_OS_WIN)
	CRITICAL_SECTION m_handle;
#elif defined(RM_OS_DARWIN)
	os_unfair_lock   m_handle;
	unsigned int     m_spin_count;
#else
	std::mutex m_mtx;
#endif
}; // FastMutex


// ===============================
// FastMutex - Implementations
// ===============================
#if defined(RM_OS_WIN)
// =========================
// Implementation - Win32
// =========================

inline FastMutex::FastMutex(unsigned int spin_count) noexcept {
	InitializeCriticalSectionEx(&m_handle, (DWORD)spin_count, 0);
}

inline FastMutex::~FastMutex() noexcept {
	DeleteCriticalSection(&m_handle);
}

inline void FastMutex::lock() noexcept {
	EnterCriticalSection(&m_handle);
}

inline void FastMutex::unlock() noexcept {
	LeaveCriticalSection(&m_handle);
}

inline bool FastMutex::try_lock() noexcept {
	if (TryEnterCriticalSection(&m_handle) != FALSE) {
		return true;
	};
	return false;
}

#elif defined(RM_OS_DARWIN)
// =========================
// Implementation - Darwin (Apple)
// =========================

inline FastMutex::FastMutex(unsigned int spin_count) noexcept
	: m_handle(OS_UNFAIR_LOCK_INIT)
	, m_spin_count(spin_count) {
}

inline FastMutex::~FastMutex() noexcept = default;

inline void FastMutex::lock() noexcept {
	for (unsigned int i = 0; i < m_spin_count; ++i) {
		if (os_unfair_lock_trylock(&m_handle)) {
			return;
		}
		RM_PAUSE_ASM();
	}
	os_unfair_lock_lock(&m_handle);
}

inline void FastMutex::unlock() noexcept {
	os_unfair_lock_unlock(&m_handle);
}

inline bool FastMutex::try_lock() noexcept {
	if (os_unfair_lock_trylock(&m_handle)) {
		return true;
	};
	return false;
}

#else

// =========================
// Implementation - Linux/Unix
// =========================
inline FastMutex::FastMutex(unsigned int /*spin_count*/) noexcept {
}

inline FastMutex::~FastMutex() noexcept {
}

inline void FastMutex::lock() noexcept {
	m_mtx.lock();
}

inline void FastMutex::unlock() noexcept {
	m_mtx.unlock();
}

inline bool FastMutex::try_lock() noexcept {
	if (m_mtx.try_lock()) {
		return true;
	}
	return false;
}
#endif // RM_OS_WIN

NAMESPACE_RIME_END
