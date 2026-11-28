#include "pdfium_render_core.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>
/* PDFium API declarations are deliberately local, to avoid a dependency on headers.
   The runtime pdfium.dll must export all symbols resolved below. */
typedef void *PDF_DOC;
typedef void *PDF_PAGE;
typedef void *PDF_BITMAP;
typedef void (__cdecl *FN_Init)(void);
typedef void (__cdecl *FN_Destroy)(void);
typedef unsigned long (__cdecl *FN_GetLastError)(void);
#define NO_SMOOTH_FLAGS (0x1000 | 0x2000 | 0x4000)
/* Layout and callback signature from PDFium public/fpdfview.h. */
typedef struct {
    unsigned long length;
    int (__cdecl *read_block)(void *, unsigned long, unsigned char *, unsigned long);
    void *param;
} PDF_FILE_ACCESS;
typedef PDF_DOC (__cdecl *FN_LoadDocument)(PDF_FILE_ACCESS *,const char *);
static int __cdecl read_block(void *param, unsigned long position,
                              unsigned char *buffer, unsigned long size) {
    HANDLE file=(HANDLE)param;
    LARGE_INTEGER offset;
    DWORD actual=0;
    offset.QuadPart=position;
    if (!SetFilePointerEx(file,offset,NULL,FILE_BEGIN)) return 0;
    return ReadFile(file,buffer,(DWORD)size,&actual,NULL) && actual==size;
}
typedef void (__cdecl *FN_CloseDocument)(PDF_DOC);
typedef int (__cdecl *FN_GetPageCount)(PDF_DOC);
typedef PDF_PAGE (__cdecl *FN_LoadPage)(PDF_DOC,int);
typedef void (__cdecl *FN_ClosePage)(PDF_PAGE);
typedef double (__cdecl *FN_GetWidth)(PDF_PAGE);
typedef double (__cdecl *FN_GetHeight)(PDF_PAGE);
typedef PDF_BITMAP (__cdecl *FN_CreateBitmap)(int,int,int);
typedef PDF_BITMAP (__cdecl *FN_CreateBitmapEx)(int,int,int,void *,int);
typedef void (__cdecl *FN_DestroyBitmap)(PDF_BITMAP);
typedef void *(__cdecl *FN_GetBuffer)(PDF_BITMAP);
typedef int (__cdecl *FN_GetStride)(PDF_BITMAP);
typedef void (__cdecl *FN_FillRect)(PDF_BITMAP,int,int,int,int,unsigned long);
typedef void (__cdecl *FN_RenderBitmap)(PDF_BITMAP,PDF_PAGE,int,int,int,int,int,int);
void pdfium_image_free(PdfiumImage *image) {
    if (!image) return;
    free(image->bgra);
    memset(image,0,sizeof(*image));
}
static int page_operation(const wchar_t *dll_path, HANDLE file,
                             unsigned max_dimension, PdfiumImage *out, int render, int antialiasing, const char **failure, unsigned long *error_code) {
    HMODULE dll=NULL;
    LARGE_INTEGER length;
    PDF_FILE_ACCESS access;
    PDF_DOC doc=NULL;
    PDF_PAGE page=NULL;
    PDF_BITMAP bmp=NULL;
    int initialized=0, success=0;
    FN_GetLastError lastError=NULL;
    FN_Init init=NULL; FN_Destroy destroy=NULL; FN_LoadDocument loadDoc=NULL;
    FN_CloseDocument closeDoc=NULL; FN_GetPageCount countPages=NULL;
    FN_LoadPage loadPage=NULL; FN_ClosePage closePage=NULL;
    FN_GetWidth getWidth=NULL; FN_GetHeight getHeight=NULL;
    FN_CreateBitmapEx createEx=NULL;
    FN_CreateBitmap createBmp=NULL; FN_DestroyBitmap destroyBmp=NULL;
    FN_GetBuffer getBuffer=NULL; FN_GetStride getStride=NULL;
    FN_FillRect fillRect=NULL; FN_RenderBitmap renderBmp=NULL;
    double pw,ph,scale;
    unsigned w,h; int stride; size_t bytes; unsigned char *source;
    *failure="invalid arguments"; *error_code=0;
    if (!out || !dll_path || file==INVALID_HANDLE_VALUE || !file || !max_dimension) return 0;
    memset(out,0,sizeof(*out));
    *failure="file size query (Win32)";
    if (!GetFileSizeEx(file,&length)) { *error_code=GetLastError(); return 0; }
    *failure="empty file or file exceeds 32-bit access limit";
    if (length.QuadPart<=0 || length.QuadPart>(LONGLONG)ULONG_MAX) return 0;
    access.length=(unsigned long)length.QuadPart;
    access.read_block=read_block; access.param=file;
    dll=LoadLibraryExW(dll_path,NULL,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dll) { *failure="DLL load (Win32)"; *error_code=GetLastError(); goto done; }
#define RESOLVE(var, type, symbol) do { var=(type)GetProcAddress(dll,symbol); if (!var) { *failure="missing export " symbol; *error_code=GetLastError(); goto done; } } while (0)
    RESOLVE(init,FN_Init,"FPDF_InitLibrary");
    RESOLVE(destroy,FN_Destroy,"FPDF_DestroyLibrary");
    RESOLVE(loadDoc,FN_LoadDocument,"FPDF_LoadCustomDocument");
    RESOLVE(closeDoc,FN_CloseDocument,"FPDF_CloseDocument");
    RESOLVE(countPages,FN_GetPageCount,"FPDF_GetPageCount");
    RESOLVE(loadPage,FN_LoadPage,"FPDF_LoadPage");
    RESOLVE(closePage,FN_ClosePage,"FPDF_ClosePage");
    RESOLVE(getWidth,FN_GetWidth,"FPDF_GetPageWidth");
    RESOLVE(getHeight,FN_GetHeight,"FPDF_GetPageHeight");
    RESOLVE(createBmp,FN_CreateBitmap,"FPDFBitmap_Create");
    RESOLVE(destroyBmp,FN_DestroyBitmap,"FPDFBitmap_Destroy");
    RESOLVE(getBuffer,FN_GetBuffer,"FPDFBitmap_GetBuffer");
    RESOLVE(getStride,FN_GetStride,"FPDFBitmap_GetStride");
    RESOLVE(fillRect,FN_FillRect,"FPDFBitmap_FillRect");
    RESOLVE(renderBmp,FN_RenderBitmap,"FPDF_RenderPageBitmap");
#undef RESOLVE
    createEx=(FN_CreateBitmapEx)GetProcAddress(dll,"FPDFBitmap_CreateEx");
    lastError=(FN_GetLastError)GetProcAddress(dll,"FPDF_GetLastError");
    init(); initialized=1;
    doc=loadDoc(&access,NULL);
    if (!doc) { *failure="document open (PDFium; 3=format, 4=password, 5=security)"; if(lastError) *error_code=lastError(); goto done; }
    if (countPages(doc)<1) { *failure="no pages"; goto done; }
    page=loadPage(doc,0);
    if (!page) { *failure="page open (PDFium)"; if(lastError) *error_code=lastError(); goto done; }
    *failure="invalid page dimensions";
    pw=getWidth(page); ph=getHeight(page);
    if (!(pw>0.0 && ph>0.0) || pw>1000000.0 || ph>1000000.0) goto done;
    if (max_dimension>8192) max_dimension=8192;
    scale=(double)max_dimension/(pw>ph?pw:ph);
    w=(unsigned)(pw*scale+0.5); h=(unsigned)(ph*scale+0.5);
    if (!w) w=1; if (!h) h=1;
    if (!render) { out->width=w; out->height=h; success=1; goto done; }
    *failure="PDFium bitmap allocation";
    /* Format 4 is FPDFBitmap_BGRA. External storage remains ours until
       after the bitmap has been destroyed. Fall back to the old path. */
    if (createEx && w<=INT_MAX/4 && (size_t)(w*4U)<=SIZE_MAX/h) {
        out->bgra=(unsigned char*)malloc((size_t)w*4U*h);
        if (out->bgra) {
            bmp=createEx((int)w,(int)h,4,out->bgra,(int)(w*4U));
            if (!bmp) { free(out->bgra); out->bgra=NULL; }
        }
    }
    if (!bmp) bmp=createBmp((int)w,(int)h,1); /* alpha=1 gives BGRA */
    if (!bmp) goto done;
    fillRect(bmp,0,0,(int)w,(int)h,0xFFFFFFFFUL);
    renderBmp(bmp,page,0,0,(int)w,(int)h,0,antialiasing?0:NO_SMOOTH_FLAGS);
    *failure="invalid bitmap buffer or stride";
    stride=getStride(bmp); source=(unsigned char*)getBuffer(bmp);
    if (!source || stride<=0 || (unsigned)stride<w*4U) goto done;
    if ((size_t)stride>SIZE_MAX/(size_t)h) goto done;
    bytes=(size_t)stride*(size_t)h;
    *failure="local bitmap allocation";
    if (out->bgra) {
        if (source!=out->bgra || (unsigned)stride!=w*4U) {
            *failure="unexpected external bitmap layout"; goto done;
        }
    } else {
        out->bgra=(unsigned char*)malloc(bytes);
        if (!out->bgra) goto done;
        memcpy(out->bgra,source,bytes);
    }
    out->width=w; out->height=h; out->stride=(unsigned)stride;
    success=1;
done:
    if (bmp && destroyBmp) destroyBmp(bmp);
    if (page && closePage) closePage(page);
    if (doc && closeDoc) closeDoc(doc);
    if (initialized && destroy) destroy();
    if (dll) FreeLibrary(dll);
    if (!success) pdfium_image_free(out);
    else { *failure=NULL; *error_code=0; }
    return success;
}

int pdfium_render_first_page(const wchar_t *dll, HANDLE file, unsigned max, int aa, PdfiumImage *out, const char **failure, unsigned long *code) { return page_operation(dll,file,max,out,1,aa,failure,code); }
int pdfium_measure_first_page(const wchar_t *dll, HANDLE file, unsigned max, PdfiumImage *out, const char **failure, unsigned long *code) { return page_operation(dll,file,max,out,0,1,failure,code); }
