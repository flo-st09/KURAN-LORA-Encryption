import shutil
import sys

Import("env")

ccache = shutil.which("ccache")
if not ccache:
    sys.stderr.write(
        "Error: ccache not found in PATH. Install ccache or run PlatformIO in an environment with ccache.\n"
    )
    env.Exit(1)

print(f"use_ccache: enabled ({ccache})")

# ESP-IDF regenerates build/specs/picolibc.specs on clean/reconfigure;
# hash compiler and specs by content instead of mtime so ccache hits survive.
env["ENV"]["CCACHE_COMPILERCHECK"] = "content"
for var in ("CCCOM", "CXXCOM"):
    cmd = env.get(var)
    if isinstance(cmd, str) and not cmd.lstrip().startswith(ccache):
        env[var] = f"{ccache} {cmd}"
