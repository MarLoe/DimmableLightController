# PlatformIO extra script. Sets the log level (CORE_DEBUG_LEVEL) of the project's
# own code to custom_debug_level, or to the DEBUG_LEVEL environment variable if it
# is set (release builds use 0). The espressif32 platform always sets it to 0
# (off) for all code, so setting it in build_flags gives a "redefined" warning for
# every file. The Arduino core and its libraries stay at 0: their log text at
# level 3 takes about 48 KB, too much for the app partition.
import os

Import("env", "projenv")

level = int(os.environ.get("DEBUG_LEVEL") or env.GetProjectOption("custom_debug_level"))
print("Log level: %d" % level)
projenv.Append(_CPPDEFFLAGS=" -UCORE_DEBUG_LEVEL -DCORE_DEBUG_LEVEL=%d" % level)
