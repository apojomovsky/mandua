// What Mandu'a adds to the library of the diagram engine: measuring text and writing PDF
// files. See mandua_pdf.rs.
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Fonts, and what was learnt about them. To be used by one thread at a time.
typedef struct ManduaPdf ManduaPdf;

typedef struct ManduaPdfSlice {
  const uint8_t* data;
  size_t size;
} ManduaPdfSlice;

// What a call gave. It has to be given back with mandua_pdf_release.
typedef struct ManduaPdfBuffer {
  uint8_t* data;
  size_t size;
} ManduaPdfBuffer;

// Styles of text, which can be added.
enum { MANDUA_PDF_BOLD = 1, MANDUA_PDF_ITALIC = 2, MANDUA_PDF_CODE = 4 };

// Reads fonts: font files, the first family for text and the one with fixed width for code,
// and the names of installed ones to use instead, or empty. Null if there is a problem, with
// the name that is not installed in `problem`.
ManduaPdf* mandua_pdf_new(const ManduaPdfSlice* fonts, size_t count,
                          ManduaPdfSlice text_family,
                          ManduaPdfSlice code_family,
                          ManduaPdfBuffer* problem);
void mandua_pdf_free(ManduaPdf* pdf);

// Width of a line of text, for a size of 1.
float mandua_pdf_measure(ManduaPdf* pdf, uint32_t style, ManduaPdfSlice text);

// Size of a PNG, JPEG, GIF, WebP or SVG file in its own units. 0 if it can be used.
int32_t mandua_pdf_extent(ManduaPdf* pdf, ManduaPdfSlice file, float* width,
                          float* height);

// Writes a document described in JSON, which refers to `files` by number. 0 if it went
// well, with the file in `out`; otherwise that says what happened.
int32_t mandua_pdf_write(ManduaPdf* pdf, ManduaPdfSlice document,
                         const ManduaPdfSlice* files, size_t count,
                         ManduaPdfBuffer* out);
void mandua_pdf_release(ManduaPdfBuffer buffer);

// Letters that no font has, with spaces between them, since the last time this was asked.
// They leave a gap.
void mandua_pdf_missing(ManduaPdf* pdf, ManduaPdfBuffer* out);

#ifdef __cplusplus
}
#endif
