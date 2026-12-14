"""Print the git commit as a C++ define, for PlatformIO's build_src_flags.

platformio.ini runs this on every build (`build_src_flags = !python tools/version.py`)
and passes what it prints to the compiler, so the About page can show exactly
which code is on the reader: "2698395", or "2698395-dirty" when there are
uncommitted changes to tracked files. Only src/ gets the flag, so a new commit
recompiles main.cpp, not the whole SDK.

The hand-set version number ("0.2") lives in src/main.cpp.
"""
import subprocess


def git(*args):
    try:
        return subprocess.check_output(["git", *args], stderr=subprocess.DEVNULL).decode().strip()
    except (OSError, subprocess.CalledProcessError):
        return ""


commit = git("rev-parse", "--short=7", "HEAD") or "unknown"
if git("status", "--porcelain", "--untracked-files=no"):
    commit += "-dirty"
# The quoting PlatformIO's docs use: the outer single quotes keep the inner
# double quotes, so the compiler sees TOME_COMMIT as a string literal.
print("'-DTOME_COMMIT=\"%s\"'" % commit)
