// What the processor can do, looked up before xenia makes code for it: x86_64 and ARM64 each have their own.
#pragma once

#include "xenia/base/platform.h"
#if XE_ARCH_ARM64
#include "xenia/base/platform_arm64.h"
namespace host = xe::arm64;
#else
#include "xenia/base/platform_amd64.h"
namespace host = xe::amd64;
#endif
