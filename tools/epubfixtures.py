"""Makes small test EPUBs for test/test_epub as a C header.

Each one packs a real-world awkwardness the reader must handle (from the
6b research): name prefixes, the package file in a subfolder, %20 and ../
in links, #fragments, linear="no", both ways of naming a cover, EPUB 2 NCX
and EPUB 3 nav contents.

    python tools/epubfixtures.py   -> test/test_epub/fixtures.h
"""

import io
import zipfile
from pathlib import Path

from zipfixtures import c_array

OUT = Path(__file__).resolve().parent.parent / "test" / "test_epub" / "fixtures.h"

CONTAINER = """<?xml version="1.0"?>
<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">
  <rootfiles>
    <rootfile full-path="{path}" media-type="application/oebps-package+xml"/>
  </rootfiles>
</container>"""


def chapter(title):
    return f"<html><body><h1 id='start'>{title}</h1><p>Text.</p></body></html>"


def pack(files):
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w") as z:
        z.writestr(zipfile.ZipInfo("mimetype"), "application/epub+zip", compress_type=zipfile.ZIP_STORED)
        for name, data in files.items():
            z.writestr(name, data, compress_type=zipfile.ZIP_DEFLATED)
    return buf.getvalue()


# EPUB 2: "opf:" and "dc:" prefixes, package in OEBPS/, a file name with a
# space, <meta name="cover">, an NCX with nesting and #fragments, a notes
# page marked linear="no", and a spine entry whose file is missing.
EPUB2_OPF = """<?xml version="1.0" encoding="utf-8"?>
<opf:package xmlns:opf="http://www.idpf.org/2007/opf" version="2.0" unique-identifier="id">
  <opf:metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
    <dc:title>
      Pride &amp; Prejudice
    </dc:title>
    <dc:creator opf:role="aut">Jane Austen</dc:creator>
    <dc:creator>A. N. Editor</dc:creator>
    <dc:language>en</dc:language>
    <opf:meta name="cover" content="cover-pic"/>
    <opf:meta name="calibre:series" content="Austen Novels"/>
    <opf:meta name="calibre:series_index" content="2.0"/>
  </opf:metadata>
  <opf:manifest>
    <opf:item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>
    <opf:item id="cover-pic" href="Images/front.jpg" media-type="image/jpeg"/>
    <opf:item id="c1" href="Text/ch%201.xhtml" media-type="application/xhtml+xml"/>
    <opf:item id="c2" href="Text/./ch2.xhtml" media-type="application/xhtml+xml"/>
    <opf:item id="notes" href="Text/notes.xhtml" media-type="application/xhtml+xml"/>
    <opf:item id="gone" href="Text/missing.xhtml" media-type="application/xhtml+xml"/>
  </opf:manifest>
  <opf:spine toc="ncx">
    <opf:itemref idref="c1"/>
    <opf:itemref idref="gone"/>
    <opf:itemref idref="c2"/>
    <opf:itemref idref="notes" linear="no"/>
  </opf:spine>
</opf:package>"""

EPUB2_NCX = """<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE ncx PUBLIC "-//NISO//DTD ncx 2005-1//EN" "http://www.daisy.org/z3986/2005/ncx-2005-1.dtd">
<ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1">
  <docTitle><text>Pride and Prejudice</text></docTitle>
  <navMap>
    <navPoint id="p1" playOrder="1">
      <navLabel><text>Volume I</text></navLabel>
      <content src="Text/ch%201.xhtml"/>
      <navPoint id="p2" playOrder="2">
        <navLabel><text>Chapter 1 &#8212; It is a truth</text></navLabel>
        <content src="Text/ch%201.xhtml#start"/>
      </navPoint>
      <navPoint id="p3" playOrder="3">
        <navLabel><text>Chapter 2</text></navLabel>
        <content src="Text/ch2.xhtml"/>
      </navPoint>
    </navPoint>
    <navPoint id="p4" playOrder="4">
      <navLabel><text>Notes</text></navLabel>
      <content src="Text/notes.xhtml"/>
    </navPoint>
  </navMap>
</ncx>"""


def epub2():
    return pack({
        "META-INF/container.xml": CONTAINER.format(path="OEBPS/content.opf"),
        "OEBPS/content.opf": EPUB2_OPF,
        "OEBPS/toc.ncx": EPUB2_NCX,
        "OEBPS/Images/front.jpg": b"\xff\xd8\xff not really a jpeg",
        "OEBPS/Text/ch 1.xhtml": chapter("Chapter 1"),
        "OEBPS/Text/ch2.xhtml": chapter("Chapter 2"),
        "OEBPS/Text/notes.xhtml": chapter("Notes"),
    })


# EPUB 3: no prefixes, package at the top, properties="cover-image" (with an
# EPUB 2 meta pointing at an HTML page, which must lose), a nav file in its
# own folder linking with ../, a landmarks <nav> before the toc <nav>, a
# heading <span> without a link, and an NCX too (the nav must win).
EPUB3_OPF = """<?xml version="1.0" encoding="UTF-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="3.0">
  <metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
    <dc:title>Shadow Slave</dc:title>
    <dc:creator>Guiltythree</dc:creator>
    <dc:language>en</dc:language>
    <meta name="cover" content="cover-page"/>
    <meta property="belongs-to-collection" id="c01">Shadow Slave</meta>
    <meta refines="#c01" property="collection-type">series</meta>
    <meta refines="#c01" property="group-position">3</meta>
  </metadata>
  <manifest>
    <item id="cover-page" href="EPUB/text/cover.xhtml" media-type="application/xhtml+xml"/>
    <item id="pic" href="EPUB/images/c.png" media-type="image/png" properties="cover-image"/>
    <item id="toc" href="EPUB/nav/nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>
    <item id="ncx" href="EPUB/toc.ncx" media-type="application/x-dtbncx+xml"/>
    <item id="a" href="EPUB/text/one.xhtml" media-type="application/xhtml+xml"/>
    <item id="b" href="EPUB/text/two.xhtml" media-type="application/xhtml+xml"/>
  </manifest>
  <spine>
    <itemref idref="cover-page"/>
    <itemref idref="a"/>
    <itemref idref="b"/>
  </spine>
</package>"""

EPUB3_NAV = """<?xml version="1.0" encoding="UTF-8"?>
<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops">
<body>
  <nav epub:type="landmarks"><ol><li><a epub:type="bodymatter" href="../text/one.xhtml">Start</a></li></ol></nav>
  <nav epub:type="toc" id="toc">
    <h1>Contents</h1>
    <ol>
      <li><span>Part One</span>
        <ol>
          <li><a href="../text/one.xhtml">Chapter 1: <i>Nightmare</i> Begins</a></li>
          <li><a href="../text/two.xhtml#s2">Chapter 2</a></li>
        </ol>
      </li>
    </ol>
  </nav>
</body>
</html>"""

EPUB3_NCX = """<ncx><navMap><navPoint><navLabel><text>From the NCX</text></navLabel>
<content src="text/one.xhtml"/></navPoint></navMap></ncx>"""


def epub3():
    return pack({
        "META-INF/container.xml": CONTAINER.format(path="package.opf"),
        "package.opf": EPUB3_OPF,
        "EPUB/nav/nav.xhtml": EPUB3_NAV,
        "EPUB/toc.ncx": EPUB3_NCX,
        "EPUB/images/c.png": b"\x89PNG not really",
        "EPUB/text/cover.xhtml": chapter("Cover"),
        "EPUB/text/one.xhtml": chapter("One"),
        "EPUB/text/two.xhtml": chapter("Two"),
    })


# Only a guess for the cover (meta points at HTML, no property), no contents
# file at all: still a readable book.
BARE_OPF = """<package><metadata><title>Bare</title><meta name="cover" content="cp"/></metadata>
<manifest>
  <item id="cp" href="cover.xhtml" media-type="application/xhtml+xml"/>
  <item id="img" href="img/Cover.JPG" media-type="image/jpeg"/>
  <item id="x" href="x.xhtml" media-type="application/xhtml+xml"/>
</manifest><spine><itemref idref="x"/></spine></package>"""


def bare():
    return pack({
        "META-INF/container.xml": CONTAINER.format(path="book.opf"),
        "book.opf": BARE_OPF,
        "img/Cover.JPG": b"\xff\xd8 not really",
        "cover.xhtml": chapter("Cover"),
        "x.xhtml": chapter("X"),
    })


def no_container():
    return pack({"book.opf": BARE_OPF, "x.xhtml": chapter("X")})


def main():
    parts = ["// Made by tools/epubfixtures.py: don't edit by hand.", "#pragma once"]
    for name, data in [("kEpub2", epub2()), ("kEpub3", epub3()), ("kBareEpub", bare()),
                       ("kNoContainerEpub", no_container())]:
        parts.append(c_array(name, data))
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text("\n\n".join(parts) + "\n", encoding="ascii")
    print(f"{OUT}: written")


if __name__ == "__main__":
    main()
