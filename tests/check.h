#pragma once

#include <cstdio>

inline int failures = 0;

#define CHECK(x)                                                                     \
	do                                                                           \
	{                                                                            \
		if (not(x))                                                          \
		{                                                                    \
			++failures;                                                  \
			std::printf("FALLO %s:%d: %s\n", __FILE_NAME__, __LINE__, #x); \
		}                                                                    \
	} while (0)

inline int finish()
{
	if (failures == 0)
		std::puts("todo correcto");
	else
		std::printf("%d fallos\n", failures);
	return failures ? 1 : 0;
}

#ifndef __FILE_NAME__
#define __FILE_NAME__ __FILE__
#endif
