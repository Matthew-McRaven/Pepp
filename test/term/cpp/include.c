#include "local.h"
#include <lib.h>
#define HDR <lib.h>
#include HDR
#include "once.h"
#include "once.h"
#include "guard.h"
#include "guard.h"
#include <next.h>
#if __has_include("local.h") && __has_include(<lib.h>) && !__has_include(<missing.h>)
has_include
#endif
