/*
** Jo Sega Saturn Engine
** Copyright (c) 2012-2026, Johannes Fetz (johannesfetz@gmail.com)
** All rights reserved.
**
** Redistribution and use in source and binary forms, with or without
** modification, are permitted provided that the following conditions are met:
**     * Redistributions of source code must retain the above copyright
**       notice, this list of conditions and the following disclaimer.
**     * Redistributions in binary form must reproduce the above copyright
**       notice, this list of conditions and the following disclaimer in the
**       documentation and/or other materials provided with the distribution.
**     * Neither the name of the Johannes Fetz nor the
**       names of its contributors may be used to endorse or promote products
**       derived from this software without specific prior written permission.
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
** ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
** WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
** DISCLAIMED. IN NO EVENT SHALL Johannes Fetz BE LIABLE FOR ANY
** DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
** (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
** LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
** ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
** (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
** SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

/*
** C++ support (compiled only for a game with .cpp files, see Compiler/COMMON/jo_engine_makefile): new and delete on
** jo_malloc() and jo_free(), and the functions that the C++ compiler and the templates of the C++ standard library call.
** No exceptions and no RTTI (-fno-exceptions, -fno-rtti): a failed new returns JO_NULL, like jo_malloc(), and an error of
** the standard library (an index out of range of at(), a vector too big...) stops the game on the error screen (JO_DEBUG)
*/

/*
** INCLUDES
*/
#include "jo/jo.h"
extern "C"
{
#include "internal/core.h"
}

/** @brief The memory of new: the memory zones added first when a global object is built (its constructor runs before
 *  main(), so before jo_core_init())
 *  @return JO_NULL if out of memory (the error screen with JO_DEBUG)
 */
static void             *jo_cpp_new(const __SIZE_TYPE__ size)
{
    void                *ptr;

    if (!__jo_core_started)
        __jo_init_memory();
    ptr = jo_malloc(size);
#ifdef JO_DEBUG
    if (ptr == JO_NULL)
        jo_core_error("new: out of memory (%d bytes)", (int)size);
#endif
    return (ptr);
}

void                    *operator new(__SIZE_TYPE__ size)
{
    return (jo_cpp_new(size));
}

void                    *operator new[](__SIZE_TYPE__ size)
{
    return (jo_cpp_new(size));
}

void                    operator delete(void *ptr) noexcept
{
    if (ptr != JO_NULL)
        jo_free(ptr);
}

void                    operator delete[](void *ptr) noexcept
{
    if (ptr != JO_NULL)
        jo_free(ptr);
}

void                    operator delete(void *ptr, __SIZE_TYPE__ size) noexcept
{
    JO_UNUSED_ARG(size);
    if (ptr != JO_NULL)
        jo_free(ptr);
}

void                    operator delete[](void *ptr, __SIZE_TYPE__ size) noexcept
{
    JO_UNUSED_ARG(size);
    if (ptr != JO_NULL)
        jo_free(ptr);
}

/** @brief An error of the standard library: shown (JO_DEBUG), then the game stops (an exception without exceptions) */
static void             __attribute__((noreturn)) jo_cpp_std_error(const char *type, const char *message)
{
#ifdef JO_DEBUG
    jo_core_error("%s: %s", type, message);
#else
    JO_UNUSED_ARG(type);
    JO_UNUSED_ARG(message);
#endif
    for (;;)
        ;
}

/*
** The functions that the templates of the standard library call instead of throw (bits/functexcept.h): all of those of
** functexcept.cc in libstdc++.a, else it would be linked with the ones it throws (multiple definitions)
*/
namespace std
{
    void                __throw_bad_exception(void) { jo_cpp_std_error("std::bad_exception", ""); }
    void                __throw_bad_alloc(void) { jo_cpp_std_error("std::bad_alloc", "out of memory"); }
    void                __throw_bad_cast(void) { jo_cpp_std_error("std::bad_cast", ""); }
    void                __throw_bad_typeid(void) { jo_cpp_std_error("std::bad_typeid", ""); }
    void                __throw_logic_error(const char *message) { jo_cpp_std_error("std::logic_error", message); }
    void                __throw_domain_error(const char *message) { jo_cpp_std_error("std::domain_error", message); }
    void                __throw_invalid_argument(const char *message) { jo_cpp_std_error("std::invalid_argument", message); }
    void                __throw_length_error(const char *message) { jo_cpp_std_error("std::length_error", message); }
    void                __throw_out_of_range(const char *message) { jo_cpp_std_error("std::out_of_range", message); }
    void                __throw_out_of_range_fmt(const char *format, ...) { jo_cpp_std_error("std::out_of_range", format); }
    void                __throw_runtime_error(const char *message) { jo_cpp_std_error("std::runtime_error", message); }
    void                __throw_range_error(const char *message) { jo_cpp_std_error("std::range_error", message); }
    void                __throw_overflow_error(const char *message) { jo_cpp_std_error("std::overflow_error", message); }
    void                __throw_underflow_error(const char *message) { jo_cpp_std_error("std::underflow_error", message); }
    void                __throw_bad_function_call() { jo_cpp_std_error("std::bad_function_call", "empty std::function"); }
#if __GNUC__ >= 11
    void                __throw_bad_array_new_length(void) { jo_cpp_std_error("std::bad_array_new_length", ""); }
#endif
}

#ifndef JO_PC // (a PC has its own)
extern "C"
{
    /** @brief The C++ compiler gives its address to __cxa_atexit() */
    void                *__dso_handle = JO_NULL;

    /** @brief Records the destructor of a global object: never called, a game doesn't return from jo_main() */
    int                 __cxa_atexit(void (*destructor)(void *), void *object, void *dso_handle)
    {
        JO_UNUSED_ARG(destructor);
        JO_UNUSED_ARG(object);
        JO_UNUSED_ARG(dso_handle);
        return (0);
    }

    /** @brief The other errors of the standard library (bad_optional_access, bad_variant_access...: abort() without
     *  exceptions), instead of the abort() of the C library (it linked its signals, its malloc and a system call trap) */
    void                abort(void)
    {
        jo_cpp_std_error("abort()", "empty std::optional or std::variant...");
    }

    /** @brief A pure virtual function called (in a constructor or a destructor of its class) */
    void                __cxa_pure_virtual(void)
    {
#ifdef JO_DEBUG
        jo_core_error("Pure virtual function called");
#endif
        for (;;)
            ;
    }
}
#endif

/*
** END OF FILE
*/
