/* PDFium render core for ThumbsPlus 10 research.
   Windows 32-bit target; independent of the unverified ThumbsPlus plugin ABI.
   All output is caller-owned. PDFium's FPDFBitmap uses BGRA for FPDFBitmap_BGRA.
   For transparent PDFs we render on opaque white. */
#ifndef PDFIUM_RENDER_CORE_H
#define PDFIUM_RENDER_CORE_H
#include <windows.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct PdfiumImage {
    unsigned width, height, stride;
    unsigned char *bgra; /* top-down BGRA, owned by caller; release with pdfium_image_free */
} PdfiumImage;
/* Returns 1 on success; 0 on error. Requires matching-architecture pdfium.dll and a readable synchronous file handle. Caller retains handle ownership. */
int pdfium_render_first_page(const wchar_t *dll_path, HANDLE file,
                             unsigned max_dimension, int antialiasing, PdfiumImage *out, const char **failure, unsigned long *error_code);
int pdfium_measure_first_page(const wchar_t *dll_path, HANDLE file, unsigned max_dimension, PdfiumImage *out, const char **failure, unsigned long *error_code);
void pdfium_image_free(PdfiumImage *image);
#ifdef __cplusplus
}
#endif
#endif
