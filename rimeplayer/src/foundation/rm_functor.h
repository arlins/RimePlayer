/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project

  This file implements function invocation as an alternative to 
  `std::function`, avoiding performance overheads associated 
  with heap memory allocation, multi-level function calls, and 
  virtual function calls.
 *******************************************************************/

#pragma once
#include <type_traits>
#include <utility>
#include <memory>
#include <cstring>
#include "rm_macros.h"

NAMESPACE_RIME_BEGIN

template <typename Signature>
class RmFunctor;

template <typename R, typename... Args>
class RmFunctor<R(Args...)> {
    static constexpr int kUserDataSize = 5;
    using RawFuncType = R(*)(void** userdata, Args...);

public:
    RmFunctor() noexcept
        : func_ptr(nullptr) {
        std::memset(userdata, 0, kUserDataSize*sizeof(void*));
    }

    RmFunctor(RawFuncType func) noexcept
        : func_ptr(func) {
        std::memset(userdata, 0, kUserDataSize*sizeof(void*));
    }

    RmFunctor(void* u0, RawFuncType func) noexcept
        : func_ptr(func) {
        std::memset(userdata, 0, kUserDataSize*sizeof(void*));
        userdata[0] = u0;
    }

    RmFunctor(void* u0, void* u1, RawFuncType func) noexcept
        : func_ptr(func) {
        std::memset(userdata, 0, kUserDataSize*sizeof(void*));
        userdata[0] = u0;
        userdata[1] = u1;
    }

    RmFunctor(void* u0, void* u1, void* u2, RawFuncType func) noexcept
        : func_ptr(func) {
        std::memset(userdata, 0, kUserDataSize*sizeof(void*));
        userdata[0] = u0;
        userdata[1] = u1;
        userdata[2] = u2;
    }

    RmFunctor(void* u0, void* u1, void* u2, void* u3, RawFuncType func) noexcept
        : func_ptr(func) {
        std::memset(userdata, 0, kUserDataSize*sizeof(void*));
        userdata[0] = u0;
        userdata[1] = u1;
        userdata[2] = u2;
        userdata[3] = u3;
    }

    RmFunctor(void* u0, void* u1, void* u2, void* u3, void* u4, RawFuncType func) noexcept
        : func_ptr(func) {
        std::memset(userdata, 0, kUserDataSize*sizeof(void*));
        userdata[0] = u0;
        userdata[1] = u1;
        userdata[2] = u2;
        userdata[3] = u3;
        userdata[4] = u4;
    }

    RmFunctor(const RmFunctor&) noexcept = default;
    RmFunctor& operator=(const RmFunctor&) noexcept = default;
    RmFunctor(RmFunctor&&) noexcept = default;
    RmFunctor& operator=(RmFunctor&&) noexcept = default;

    R operator()(Args... args) {
        return invoke_impl(typename std::is_void<R>::type(), std::forward<Args>(args)...);
    }

    explicit operator bool() const noexcept {
        return func_ptr != nullptr;
    }

private:
    R invoke_impl(std::true_type, Args&&... args) {
        if (func_ptr) {
            func_ptr(userdata, std::forward<Args>(args)...);
        }
    }

    R invoke_impl(std::false_type, Args&&... args) {
        if (func_ptr) {
            return func_ptr(userdata, std::forward<Args>(args)...);
        }
        return R();
    }

private:
    void* userdata[5];
    RawFuncType func_ptr;
};

NAMESPACE_RIME_END