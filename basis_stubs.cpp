/*
 *  Symbols the transcoder needs that the solvers do not export, defined in
 *  the module so that it never calls out for them. Only for the WebAssembly
 *  build: a native build keeps its own C and C++ libraries.
 *
 *  - cosf, ldexpf, isalpha: absent from mm_solver_minimal_1.0.1's libc;
 *  - vprintf: only reached by the transcoder's debug messages, which are off;
 *    they are dropped;
 *  - std::__libcpp_verbose_abort and std::terminate: libc++'s report of a
 *    broken precondition, and the end of a program that cannot go on, the
 *    second absent from mm_solver_minimal_1.0.1; both reduced to abort();
 *  - std::__sort for unsigned int: libc++ declares that instantiation extern,
 *    to be found in its shared library; it is defined here instead.
 */
#ifdef __EMSCRIPTEN__

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

extern "C" {

float cosf(float x)
{
	return (float)cos((double)x);
}

float ldexpf(float x, int e)
{
	return (float)ldexp((double)x, e);
}

int isalpha(int c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

int vprintf(const char *fmt, va_list ap)
{
	(void)fmt;
	(void)ap;
	return 0;
}

}

namespace std { inline namespace __2 {
[[noreturn]] void __libcpp_verbose_abort(const char *, ...) noexcept
{
	abort();
}
} }

namespace std {
[[noreturn]] void terminate() noexcept
{
	abort();
}
}

/* std::sort on unsigned ints lands on this libc++ symbol; its body lives
 * only in libc++'s shared library, so it is defined here under its mangled
 * name, as a heap sort, which does not call back into it. */
void basis_sort_unsigned(unsigned int *first, unsigned int *last, std::__less<unsigned int, unsigned int> &)
	__asm__("_ZNSt3__26__sortIRNS_6__lessIjjEEPjEEvT0_S5_T_");
void basis_sort_unsigned(unsigned int *first, unsigned int *last, std::__less<unsigned int, unsigned int> &)
{
	std::make_heap(first, last);
	std::sort_heap(first, last);
}

#endif
