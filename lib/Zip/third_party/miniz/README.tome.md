# miniz (third-party)

From https://github.com/richgel999/miniz, release 3.1.2 (miniz-3.1.2.zip,
downloaded 2026-12-15). MIT licence: see LICENSE in this folder.

Files are unchanged. Tome compiles only the decompressor (tinfl) and the
CRC-32, through lib/Zip/src/Miniz.h and lib/Zip/src/MinizBuild.c, which switch
the rest off and rename the public symbols (the ESP32-S3 ROM has its own,
older tinfl under the same names, and the linker would pick the ROM's).
