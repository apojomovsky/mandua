# Compiles the desktop app for Windows, on Linux: a trial for now. Made from the
# development image, which does not change, and with the same versions of everything.
# ENGINES is as in android.Dockerfile.
ARG BASE ENGINE ENGINES=compiled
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
RUN cd /reach && PATH=/opt/mingw/bin:$PATH \
    CARGO_TARGET_X86_64_PC_WINDOWS_GNULLVM_LINKER=x86_64-w64-mingw32-clang \
    CC_x86_64_pc_windows_gnullvm=x86_64-w64-mingw32-clang \
    AR_x86_64_pc_windows_gnullvm=llvm-ar \
    cargo rustc --lib --crate-type cdylib --release --locked \
      --target x86_64-pc-windows-gnullvm -Zbuild-std=std,panic_unwind \
      -Zbuild-std-features=optimize_for_size,panic-unwind \
    && mkdir -p /opt/windows-reach/lib \
    && cp target/x86_64-pc-windows-gnullvm/release/mandua_reach.dll \
          target/x86_64-pc-windows-gnullvm/release/libmandua_reach.dll.a /opt/windows-reach/lib/

FROM scratch AS compiled
COPY --from=diagrams /opt/windows-merman /opt/windows-merman
COPY --from=diagrams /opt/windows-reach /opt/windows-reach

FROM ${ENGINES} AS engines

# The editor needs a header that another C++ library brings by itself.
FROM tools AS widgets
ADD --checksum=sha256:c74784904109d7229e6894c85cfa068f1106a4a07c144afd78af41f373ee0fe6 \
    https://github.com/wxWidgets/wxWidgets/releases/download/v3.2.8/wxWidgets-3.2.8.tar.bz2 /wx.tar.bz2
# Of several files of a font, GDI+ uses only the first and imitates its bold and its italic. So
# each has its own collection here, and the end of its name says what it is.
COPY <<'END' /styles.py
path = "/wx/src/msw/graphics.cpp"
text = open(path).read()

def replace(old, new):
    global text
    assert text.count(old) == 1, old
    text = text.replace(old, new)

replace("Gdiplus::FontFamily* gs_pFontFamily = NULL;\n", """Gdiplus::FontFamily* gs_pFontFamily = NULL;
int gs_privateFontCount = 0;
""")
start = text.index("        const int count = gs_privateFonts->GetFamilyCount();")
end = text.index("            wchar_t familyName[LF_FACESIZE];")
text = text[:start] + """        const wxString kind = style & FontStyleBold
            ? (style & FontStyleItalic ? "-BoldItalic" : "-Bold")
            : (style & FontStyleItalic ? "-Italic" : "-Regular");
        for ( int j = 0 ; j < gs_privateFontCount; j++ )
        {
            if ( !wxGetPrivateFontFileNames()[j].BeforeLast('.').EndsWith(kind) )
                continue;
""" + text[end:]
replace("gs_privateFonts = new Gdiplus::PrivateFontCollection();",
        "gs_privateFonts = new Gdiplus::PrivateFontCollection[n];\n"
        "            gs_pFontFamily = new Gdiplus::FontFamily[n];\n"
        "            gs_privateFontCount = n;")
replace("                gs_privateFonts->AddFontFile(fname.wc_str());",
        "                int found = 0;\n"
        "                gs_privateFonts[i].AddFontFile(fname.wc_str());\n"
        "                gs_privateFonts[i].GetFamilies(1, &gs_pFontFamily[i], &found);")
replace("""            }

            gs_pFontFamily = new Gdiplus::FontFamily[n];
""", "            }\n")
replace("            delete gs_privateFonts;", "            delete[] gs_privateFonts;")
open(path, "w").write(text)
END
RUN mkdir -p /wx/build && tar xf /wx.tar.bz2 -C /wx --strip-components=1 && python3 /styles.py \
    && cd /wx/build \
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
COPY --from=engines /opt/windows-merman /opt/windows-merman
COPY --from=engines /opt/windows-reach /opt/windows-reach
RUN cp -R /opt/merman/include /opt/merman/version /opt/windows-merman/ \
    && cp -R /opt/reach/include /opt/reach/version /opt/windows-reach/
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
RUN apt-get update && apt-get install -y --no-install-recommends nsis librsvg2-bin \
    && rm -rf /var/lib/apt/lists/*
RUN chmod -R a+rX /opt/mingw /opt/windows-merman /opt/windows-reach /opt/windows-wx /opt/overlay
