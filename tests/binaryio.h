// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams

#pragma once

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#endif

/** The test tools read their case from standard input and write the result
 * to standard output, and both are compared byte by byte. On Windows the
 * C runtime would translate line ends in between; this stops it. */
inline void useBinaryStandardStreams()
{
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
}
