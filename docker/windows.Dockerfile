# Compiles the desktop app for Windows, on Linux: a trial for now. Made from the
# development image, which does not change, and with the same versions of everything.
ARG BASE ENGINE
FROM ${BASE} AS tools
ADD --checksum=sha256:7f4e94c4c3a22644d55d161c15c3c0cb4aae2373a83af87e460bb8c0af7058be \
    https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/llvm-mingw-20261215-ucrt-ubuntu-22.04-x86_64.tar.xz /mingw.tar.xz
RUN mkdir /opt/mingw && tar xf /mingw.tar.xz -C /opt/mingw --strip-components=1 \
    && rm -r /mingw.tar.xz /opt/mingw/i686-w64-mingw32 /opt/mingw/a*-w64-mingw32*

# Draws diagrams, as in the development image.
FROM ${ENGINE} AS diagrams
COPY --from=tools /opt/mingw /opt/mingw
# On Windows it only offers what is on a list, which does not know of our functions.
RUN for name in new free measure extent write missing release; do \
      sed -i "s/merman_get_native_api\\\\n/&    mandua_pdf_$name\\\\n/" crates/merman-ffi/build.rs; \
    done && [ "$(grep -o mandua_pdf_ crates/merman-ffi/build.rs | wc -l)" = 7 ]
RUN PATH=/opt/mingw/bin:$PATH \
    CARGO_TARGET_X86_64_PC_WINDOWS_GNULLVM_LINKER=x86_64-w64-mingw32-clang \
    cargo rustc -p merman-ffi --lib --crate-type cdylib --release --locked --no-default-features \
      --features all-diagrams,svg,parity-svg,layout-dagre,layout-cytoscape,png,ascii,system-fonts \
      --target x86_64-pc-windows-gnullvm -Zbuild-std=std,panic_unwind \
      -Zbuild-std-features=optimize_for_size,panic-unwind \
    && mkdir -p /opt/windows-merman/lib \
    && cp target/x86_64-pc-windows-gnullvm/release/merman_ffi.dll \
          target/x86_64-pc-windows-gnullvm/release/libmerman_ffi.dll.a /opt/windows-merman/lib/

# The editor needs a header that another C++ library brings by itself.
FROM tools AS widgets
ADD --checksum=sha256:c74784904109d7229e6894c85cfa068f1106a4a07c144afd78af41f373ee0fe6 \
    https://github.com/wxWidgets/wxWidgets/releases/download/v3.2.8/wxWidgets-3.2.8.tar.bz2 /wx.tar.bz2
RUN mkdir -p /wx/build && tar xf /wx.tar.bz2 -C /wx --strip-components=1 && cd /wx/build \
    && export PATH=/opt/mingw/bin:$PATH && unset CC CXX LDFLAGS \
    && ../configure --prefix=/opt/windows-wx --host=x86_64-w64-mingw32 --build=x86_64-linux-gnu \
       --with-msw --disable-shared --disable-debug_flag \
       --disable-mediactrl --disable-propgrid --disable-ribbon --disable-richtext \
       --disable-webview --disable-xrc --without-libtiff --without-opengl \
       --with-expat=builtin --with-libjpeg=builtin --with-libpng=builtin \
       --with-regex=builtin --with-zlib=builtin \
       CFLAGS="-Os -ffunction-sections -fdata-sections" \
       CXXFLAGS="-Os -ffunction-sections -fdata-sections -include algorithm" \
    && make -j"$(nproc)" && make install

FROM tools
COPY --from=diagrams /opt/windows-merman /opt/windows-merman
RUN cp -R /opt/merman/include /opt/merman/version /opt/windows-merman/
COPY --from=widgets /opt/windows-wx /opt/windows-wx
COPY <<'END' /opt/overlay/triplets/x64-mingw-mandua.cmake
include(/opt/overlay/triplets/x64-linux.cmake)
set(VCPKG_CMAKE_SYSTEM_NAME MinGW)
set(VCPKG_CHAINLOAD_TOOLCHAIN_FILE /opt/mingw/toolchain.cmake)
set(VCPKG_ENV_PASSTHROUGH PATH)
END
COPY <<'END' /opt/mingw/toolchain.cmake
set(CMAKE_SYSTEM_NAME Windows)
# What the libraries are allowed to expect.
set(CMAKE_SYSTEM_VERSION 10.0)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER /opt/mingw/bin/x86_64-w64-mingw32-clang)
set(CMAKE_CXX_COMPILER /opt/mingw/bin/x86_64-w64-mingw32-clang++)
set(CMAKE_RC_COMPILER /opt/mingw/bin/x86_64-w64-mingw32-windres)
set(CMAKE_FIND_ROOT_PATH /opt/mingw/x86_64-w64-mingw32 ${CMAKE_FIND_ROOT_PATH})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)
END
ENV PATH=/opt/mingw/bin:$PATH
ENV CC= CXX= LDFLAGS=
# The installer, and pictures for the icon.
RUN apt-get update && apt-get install -y --no-install-recommends nsis librsvg2-bin fonttools \
    && rm -rf /var/lib/apt/lists/*
# GDI+, which draws a part of the texts, does not know the curves of OpenType fonts.
COPY <<'END' /opt/truetype.py
import pathlib, sys
from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTFont, newTable

for path in pathlib.Path(sys.argv[1]).glob("*.otf"):
    font = TTFont(path)
    order, glyphs, drawn = font.getGlyphOrder(), font.getGlyphSet(), {}
    for name in order:
        pen = TTGlyphPen(None)
        glyphs[name].draw(Cu2QuPen(pen, 1.0, reverse_direction=True))
        drawn[name] = pen.glyph()
    font["loca"] = newTable("loca")
    font["glyf"] = glyf = newTable("glyf")
    glyf.glyphOrder, glyf.glyphs = order, drawn
    for name in order:
        drawn[name].recalcBounds(glyf)
        font["hmtx"][name] = (font["hmtx"][name][0], getattr(drawn[name], "xMin", 0))
    maxp = font["maxp"]
    maxp.tableVersion = 0x00010000
    for name in ("maxTwilightPoints", "maxStorage", "maxFunctionDefs", "maxInstructionDefs",
                 "maxStackElements", "maxSizeOfInstructions", "maxComponentElements"):
        setattr(maxp, name, 0)
    maxp.maxZones = 1
    # Smooth at every size, as it has no instructions for small ones.
    font["gasp"] = gasp = newTable("gasp")
    gasp.version, gasp.gaspRange = 1, {0xFFFF: 0x000F}
    del font["CFF "]
    if "VORG" in font:
        del font["VORG"]
    font.sfntVersion = "\0\1\0\0"
    font.save(path.with_suffix(".ttf"))
    path.unlink()
END
RUN python3 /opt/truetype.py /opt/fonts
RUN chmod -R a+rX /opt/mingw /opt/windows-merman /opt/windows-wx /opt/overlay
