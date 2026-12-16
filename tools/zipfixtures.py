"""Makes the test ZIPs for test/test_zip as a C header.

Python's own zipfile writes them, so the C++ reader is checked against an
independent implementation (sizes, CRCs and deflate streams all come from
Python and zlib).

    python tools/zipfixtures.py   -> test/test_zip/fixtures.h
"""

import io
import random
import zipfile
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / "test" / "test_zip" / "fixtures.h"

CHAPTER = (
    '<?xml version="1.0" encoding="utf-8"?>\n'
    "<html><body><h1>Chapter 1</h1><p>It was a dark and stormy night.</p></body></html>\n"
)


def big_text():
    """~120 KB of made-up words: compresses to well over one 8 KB card read."""
    rng = random.Random(1234)
    words = ["shadow", "slave", "sunny", "nephis", "cassie", "dream", "realm", "nightmare", "spell", "echo",
             "rune", "soul", "core", "awakened", "ascended", "legacy", "aspect", "flaw", "memory", "shard"]
    out = []
    size = 0
    while size < 120_000:
        w = rng.choice(words) + ("." if rng.random() < 0.1 else "") + " "
        if rng.random() < 0.3:
            w = str(rng.randint(0, 99999)) + " "
        out.append(w)
        size += len(w)
    return "".join(out).encode()


class NoSeek(io.RawIOBase):
    """A stream zipfile can't seek in: it then writes data descriptors (flag
    bit 3, sizes after the data, zeros in the local header), like some EPUB
    makers do."""

    def __init__(self):
        self.data = bytearray()

    def writable(self):
        return True

    def write(self, b):
        self.data += b
        return len(b)


def make_book():
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w") as z:
        z.writestr(zipfile.ZipInfo("mimetype"), "application/epub+zip", compress_type=zipfile.ZIP_STORED)
        z.writestr("OEBPS/ch01.xhtml", CHAPTER, compress_type=zipfile.ZIP_DEFLATED)
        z.writestr("empty.txt", b"", compress_type=zipfile.ZIP_STORED)
        # A stored file holding the end record's signature: must not fool the search.
        z.writestr("trap.bin", b"PK\x05\x06" + b"\x00" * 30, compress_type=zipfile.ZIP_STORED)
        z.writestr("OEBPS/big.txt", big_text(), compress_type=zipfile.ZIP_DEFLATED)
        z.comment = b"a comment at the end of the archive"
    return buf.getvalue()


def make_streamed():
    s = NoSeek()
    with zipfile.ZipFile(s, "w", compression=zipfile.ZIP_DEFLATED) as z:
        with z.open("streamed.txt", "w") as f:  # deflated, sizes in a data descriptor
            f.write(b"written without seeking " * 200)
    return bytes(s.data)


def c_array(name, data):
    lines = [f"const unsigned char {name}[] = {{"]
    for i in range(0, len(data), 20):
        lines.append("  " + ", ".join(str(b) for b in data[i:i + 20]) + ",")
    lines.append("};")
    lines.append(f"const unsigned int {name}Size = {len(data)};")
    return "\n".join(lines)


def main():
    book = make_book()
    streamed = make_streamed()
    big = big_text()
    text = "\n\n".join([
        "// Made by tools/zipfixtures.py: don't edit by hand.",
        "#pragma once",
        f"// OEBPS/big.txt: {len(big)} bytes.\nconst unsigned int kBigTextSize = {len(big)};",
        c_array("kBookZip", book),
        c_array("kStreamedZip", streamed),
    ])
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(text + "\n", encoding="ascii")
    print(f"{OUT}: book {len(book)} bytes, streamed {len(streamed)} bytes")


if __name__ == "__main__":
    main()
