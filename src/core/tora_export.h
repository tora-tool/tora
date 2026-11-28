////////////////////////////////////////////////////////////////////////////////
// The Loki Library
// Copyright (c) 2006 Peter Kümmel
// Permission to use, copy, modify, distribute and sell this software for any
//     purpose is hereby granted without fee, provided that the above copyright
//     notice appear in all copies and that both that copyright notice and this
//     permission notice appear in supporting documentation.
// The author makes no representations about the
//     suitability of this software for any purpose. It is provided "as is"
//     without express or implied warranty.
////////////////////////////////////////////////////////////////////////////////
#ifndef TORA_EXPORT_H
#define TORA_EXPORT_H

// $Id: foo_export.h 760 2006-10-17 20:36:13Z syntheticpp $


#if defined(_WIN32)
#define TORA_EXPORT_SPEC __declspec(dllexport)
#define TORA_IMPORT_SPEC __declspec(dllimport)
#else
#define TORA_EXPORT_SPEC __attribute__((visibility("default")))
#define TORA_IMPORT_SPEC
#endif

// Theat all the test programs the same way as the main .EXE file
#if defined(test01_EXPORTS) \
    || defined(test02_EXPORTS) \
    || defined(test03_EXPORTS) \
    || defined(test04_EXPORTS) \
    || defined(test05_EXPORTS) \
    || defined(test06_EXPORTS) \
    || defined(test07_EXPORTS) \
    || defined(test08_EXPORTS) \
    || defined(test09_EXPORTS) \
    || defined(test10_EXPORTS) \
    || defined(test11_EXPORTS) \
    || defined(test12_EXPORTS) \
    || defined(test13_EXPORTS) \
    || defined(test14_EXPORTS) \
    || defined(test15_EXPORTS) \
    || defined(test16_EXPORTS) \
    || defined(test17_EXPORTS) \
    || defined(test18_EXPORTS) \
    || defined(test19_EXPORTS)

#define tora_EXPORTS
#endif

// Note: please don't be confused. We do not make any tora.so.
// On Windows we just need tora.lib to be generated.
// This file is needed by connection provider plugins to refer undefined symbols
// See: src/CMakeLists.txt:SET_TARGET_PROPERTIES(${EXE_NAME} PROPERTIES ENABLE_EXPORTS ON)
#if defined(tora_EXPORTS)
#   define TORA_MAKE_DLL
#else
#   define TORA_DLL
#endif

#if (defined(TORA_MAKE_DLL) && defined(TORA_DLL)) || \
    (defined(TORA_MAKE_DLL) && defined(TORA_STATIC)) || \
    (defined(TORA_DLL) && defined(TORA_STATIC))
#error export macro error: you could not build AND use the library
#endif

#ifdef TORA_MAKE_DLL
#define TORA_EXPORT TORA_EXPORT_SPEC
#endif

#ifdef TORA_DLL
#define TORA_EXPORT TORA_IMPORT_SPEC
#endif

#ifdef TORA_STATIC
#define TORA_EXPORT
#endif

#if !defined(TORA_EXPORT) && !defined(EXPLICIT_EXPORT)
#define TORA_EXPORT
#endif

#ifndef TORA_EXPORT
#error export macro error: TORA_EXPORT was not defined, disable EXPLICIT_EXPORT or define a export specification
#endif

#endif
