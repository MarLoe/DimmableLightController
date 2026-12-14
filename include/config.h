// Compile-time configuration: secrets and defaults.
#pragma once

#if __has_include("secrets.load.h")
#include "secrets.load.h"
#else
#warning "No include/secrets.load.h: production build with secrets.example.h (no default WiFi, select one at runtime). For development, copy secrets.example.h to secrets.load.h."
#include "secrets.example.h"
#endif
