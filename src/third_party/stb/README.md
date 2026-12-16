# stb_image (borrowed)

- File: `stb_image.h`, unchanged
- Version: v2.34
- From: https://github.com/nothings/stb (by Sean Barrett), downloaded 2026-12-16
- License: public domain or MIT, your choice (the notice is at the end of the file)
- Used for: PROGRESSIVE JPEG book covers only, which the ESP32-S3's ROM JPEG
  decoder can't read. Compiled once, in `src/StbJpeg.cpp`, with only its JPEG
  code (STBI_ONLY_JPEG) and its memory in PSRAM.
