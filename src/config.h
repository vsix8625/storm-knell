#pragma once
#define SK_VERSION_MAJOR 0
#define SK_VERSION_MINOR 18
#define SK_VERSION_PATCH 6
#define SK_VERSION_STRING "0.18.6"
#if __has_include("sk_git.h")
#include "sk_git.h"
#endif
#ifndef SK_GIT_HEAD
#define SK_GIT_HEAD "unknown"
#endif
#ifndef SK_GIT_DESCRIBE
#define SK_GIT_DESCRIBE "unknown"
#endif
