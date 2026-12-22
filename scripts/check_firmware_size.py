# PlatformIO extra script. Fails the build when firmware.bin doesn't fit its app
# partition, as boards couldn't install it as an update. PlatformIO's own size
# check misses this: it leaves out the C++ exception data (.eh_frame, over
# 100 KB).
import os

from SCons.Script import AlwaysBuild, Default

Import("env")

# Warn when less than this is left.
LOW_SPACE_BYTES = 16 * 1024


def check_firmware_size(target, source, env):
    size = os.path.getsize(source[0].get_abspath())
    # Set by the platform from the partition table.
    partition = int(env.BoardConfig().get("upload.maximum_size"))
    free = partition - size
    print("Firmware file: %.1f%% of its partition (%d of %d bytes, %d free)"
          % (100.0 * size / partition, size, partition, free))
    if free < 0:
        print("Error: firmware.bin is %d bytes too big for its app partition" % -free)
        return 1
    if free < LOW_SPACE_BYTES:
        print("Warning: only %d bytes are left in the app partition" % free)
    return 0


# Like PlatformIO's own check, runs on every build, even when firmware.bin is
# unchanged, and before every upload.
check = env.Alias("checkfirmwaresize", "$BUILD_DIR/${PROGNAME}.bin",
                  env.VerboseAction(check_firmware_size, "Checking firmware file size"))
AlwaysBuild(check)
Default(check)
env.Depends("upload", check)
