#ifndef NARROW_FORMAT_VARIADIC_HPP
#define NARROW_FORMAT_VARIADIC_HPP
#include <stddef.h>

// Cdecl variadic wrapper at 0x452ca0. The CRT controls formatting and errors.
int narrow_format_variadic(char* destination, size_t size, const char* format, ...);

#endif
