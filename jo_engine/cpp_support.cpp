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
** jo_malloc() and jo_free(), and the functions that the C++ compiler calls. No exceptions and no RTTI (-fno-exceptions,
** -fno-rtti): a failed new returns JO_NULL, like jo_malloc()
*/

/*
** INCLUDES
*/
#include "jo/jo.h"

void                    *operator new(__SIZE_TYPE__ size)
{
    return (jo_malloc(size));
}

void                    *operator new[](__SIZE_TYPE__ size)
{
    return (jo_malloc(size));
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

/*
** END OF FILE
*/
