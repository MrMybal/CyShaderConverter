#pragma once
#if defined(_WIN32) && !defined(CYSC_STATIC)
#ifdef CYSC_BUILDING_LIBRARY
#define CYSHADERCONVERTER_API __declspec(dllexport)
#else
#define CYSHADERCONVERTER_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) && !defined(CYSC_STATIC)
#define CYSHADERCONVERTER_API __attribute__((visibility("default")))
#else
#define CYSHADERCONVERTER_API
#endif
