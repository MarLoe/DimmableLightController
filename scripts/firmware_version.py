# PlatformIO extra script. Defines:
#   FIRMWARE_VERSION  from git: the tag for a release build (e.g. "v1.2.0"),
#                     otherwise something like "v1.2.0-3-gabc1234-dirty" or a
#                     bare commit hash
#   FIRMWARE_ENV      the PlatformIO env, e.g. "matter_light_controller_pwm"; a
#                     board downloads DimmableLight-<env>.bin from releases
import subprocess

Import("env")

try:
    version = subprocess.check_output(
        ["git", "describe", "--tags", "--always", "--dirty"],
        cwd=env.subst("$PROJECT_DIR"),
        stderr=subprocess.DEVNULL,
        text=True,
    ).strip()
except Exception:
    version = "unknown"

print("Firmware version: %s" % version)
env.Append(CPPDEFINES=[
    ("FIRMWARE_VERSION", env.StringifyMacro(version)),
    ("FIRMWARE_ENV", env.StringifyMacro(env["PIOENV"])),
])
