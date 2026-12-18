// Copyright 2026 XMOS LIMITED.
// This Software is subject to the terms of the XMOS Public Licence: Version 1.

#ifndef TEST_SAFESTRING_H_
#define TEST_SAFESTRING_H_

#include <string.h>

/* The shared text helpers check space before calling these functions.
 * Use the host C library in place of the XC string functions. */
#define safestrlen strlen
#define safestrcpy strcpy

#endif
