#include "impl.hpp"
#include <stdarg.h>
#include <stdint.h>

#ifdef _MSC_VER
#include <stdio.h>
#else
// Inject the two CRT operations in the freestanding behavioral harness.
extern "C" int recovered_vsnprintf_s(char*, size_t, size_t, const char*, va_list);
extern "C" int recovered_vscprintf(const char*, va_list);
#endif

int narrow_format_variadic(char* destination, size_t size, const char* format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    int result = -1;
    if (size != 0) {
#ifdef _MSC_VER
        result = _vsnprintf_s(destination, size, static_cast<size_t>(-1), format, arguments);
#else
        result = recovered_vsnprintf_s(destination, size, static_cast<size_t>(-1), format, arguments);
#endif
    }
    if (result == -1) {
#ifdef _MSC_VER
        result = _vscprintf(format, arguments);
#else
        result = recovered_vscprintf(format, arguments);
#endif
    }
    va_end(arguments);
    return result;
}
