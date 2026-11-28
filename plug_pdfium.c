/* ThumbsPlus 10 x86 PDFium first-page loader for .pdf files. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "pdfium_render_core.h"

#pragma pack(push,4)
typedef struct TPPluginRegistration {
    uint32_t interface_version, flags;
    const char *display_name, *extensions, *version_text;
    void *get_info, *load, *options;
} TPPluginRegistration;
#pragma pack(pop)
typedef char assert_size[(sizeof(TPPluginRegistration)==32)?1:-1];
typedef char assert_load[(offsetof(TPPluginRegistration,load)==24)?1:-1];

/* Logging is configured once outside DllMain. */
static int logging_enabled=0;
static void trace(const char *message) {
    char path[MAX_PATH];
    const char suffix[] = "ThumbsPlus10_pdfium_v22.log";
    DWORD n, written;
    unsigned i;
    HANDLE file;
    if (!logging_enabled) return;
    n = GetTempPathA(MAX_PATH, path);
    if (!n || n >= MAX_PATH || n + sizeof(suffix) > MAX_PATH) return;
    for (i=0; i<sizeof(suffix); ++i) path[n+i]=suffix[i];
    file=CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                     NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return;
    WriteFile(file, message, (DWORD)lstrlenA(message), &written, NULL);
    CloseHandle(file);
}

/* plug_ipp.tpp copies 0x48 DWORDs from the host-provided callback table. */
static uint32_t host_callbacks[0x48];
/* Keep the successful v5 registration and context layout. */
#define PPM 3780u
#define DEFAULT_MAX_DIM 1600u
#define MIN_MAX_DIM 256u
#define MAX_MAX_DIM 3200u
static unsigned configured_max_dim = DEFAULT_MAX_DIM;
static INIT_ONCE config_once = INIT_ONCE_STATIC_INIT;
static int configured_antialiasing=1;
static SRWLOCK pdfium_lock = SRWLOCK_INIT;
static HMODULE plugin_module;
/* Bounded round-robin dimensions cache, protected by pdfium_lock. */
#define CACHE_COUNT 8u
static unsigned cache_next;
static struct {
    int valid;
    BY_HANDLE_FILE_INFORMATION stamp;
    wchar_t path[1024];
    unsigned width, height;
} dimensions_cache[CACHE_COUNT];
static int same_stamp(const BY_HANDLE_FILE_INFORMATION *a,
                      const BY_HANDLE_FILE_INFORMATION *b) {
    return a->dwVolumeSerialNumber == b->dwVolumeSerialNumber &&
           a->nFileIndexHigh == b->nFileIndexHigh &&
           a->nFileIndexLow == b->nFileIndexLow &&
           a->nFileSizeHigh == b->nFileSizeHigh &&
           a->nFileSizeLow == b->nFileSizeLow &&
           CompareFileTime(&a->ftLastWriteTime, &b->ftLastWriteTime) == 0 &&
           CompareFileTime(&a->ftCreationTime, &b->ftCreationTime) == 0;
}
/* Resolve the DLL beside this plugin, not beside the current document. */
static int resolve_pdfium_path(wchar_t *path, DWORD capacity) {
    static const wchar_t name[] = L"pdfium.dll";
    DWORD n, i;
    if (!plugin_module) return 0;
    n = GetModuleFileNameW(plugin_module, path, capacity);
    if (!n || n >= capacity) return 0;
    while (n && path[n-1] != L'\\') --n;
    if (!n || capacity-n < sizeof(name)/sizeof(name[0])) return 0;
    for (i=0; i<sizeof(name)/sizeof(name[0]); ++i) path[n+i]=name[i];
    return 1;
}
/* Initialized once before registration or any callback; never from DllMain. */
static BOOL CALLBACK read_render_config(PINIT_ONCE once, PVOID parameter, PVOID *context) {
    wchar_t path[1024], value[64];
    DWORD n;
    unsigned i, dim=0;
    char line[96];
    static const wchar_t ini_name[]=L"pdfium.ini";
    (void)once; (void)parameter; (void)context;
    if (resolve_pdfium_path(path,1024)) {
        n=(DWORD)lstrlenW(path);
        while (n && path[n-1]!=L'\\') --n;
        if (n && 1024u-n>=sizeof(ini_name)/sizeof(ini_name[0])) {
            for(i=0;i<sizeof(ini_name)/sizeof(ini_name[0]);++i) path[n+i]=ini_name[i];
            n=GetPrivateProfileStringW(L"Diagnostics",L"Logging",L"0",value,64,path);
            logging_enabled=(n==1 && value[0]==L'1');
            n=GetPrivateProfileStringW(L"Rendering",L"Antialiasing",L"1",value,64,path);
            configured_antialiasing=!(n==1 && value[0]==L'0');
            n=GetPrivateProfileStringW(L"Rendering",L"MaxDimension",L"1600",value,64,path);
            if (n && n<63) {
                for(i=0;i<n;++i) {
                    if (value[i]<L'0' || value[i]>L'9' || dim>MAX_MAX_DIM) break;
                    dim=dim*10u+(unsigned)(value[i]-L'0');
                }
                if (i==n && dim>=MIN_MAX_DIM && dim<=MAX_MAX_DIM) configured_max_dim=dim;
                else trace("Invalid MaxDimension; using default 1600\r\n");
            } else trace("Invalid MaxDimension; using default 1600\r\n");
        }
    }
    sprintf_s(line,sizeof(line),"Rendering MaxDimension=%u\r\n",configured_max_dim);
    trace(line);
    sprintf_s(line,sizeof(line),"Rendering Antialiasing=%d\r\n",configured_antialiasing);
    trace(line);
    return TRUE;
}
static void ensure_config(void) {
    InitOnceExecuteOnce(&config_once,read_render_config,NULL,NULL);
}
/* Log only failed paths; hex preserves bytes even on non-Unicode log viewers. */
static void trace_filename_failure(const char *path, DWORD error) {
    char line[8192];
    wchar_t candidate[1024];
    unsigned i, j, cp, len;
    int n, used;
    DWORD attr, attr_error;
    used = sprintf_s(line, sizeof(line), "filename failure: Win32=%lu ACP=%u OEMCP=%u\r\nraw bytes:",
                     (unsigned long)error, GetACP(), GetOEMCP());
    if (used < 0) return;
    for (i=0; i<1023 && path[i]; ++i) {
        n=sprintf_s(line+used,sizeof(line)-(size_t)used," %02X",(unsigned)(unsigned char)path[i]);
        if (n<0) return;
        used+=n;
    }
    sprintf_s(line+used,sizeof(line)-(size_t)used,"%s\r\n",path[i]?" (truncated)":"");
    trace(line);
    for (i=0;i<2;++i) {
        cp=i?CP_UTF8:CP_ACP;
        n=MultiByteToWideChar(cp,MB_ERR_INVALID_CHARS,path,-1,candidate,1024);
        if (!n) {
            error=GetLastError();
            sprintf_s(line,sizeof(line),"%s conversion failed: Win32=%lu\r\n",i?"UTF-8":"ACP",(unsigned long)error);
            trace(line); continue;
        }
        len=(unsigned)n-1;
        attr=GetFileAttributesW(candidate);
        attr_error=attr==INVALID_FILE_ATTRIBUTES?GetLastError():0;
        used=sprintf_s(line,sizeof(line),"%s attributes: Win32=%lu; UTF-16:",i?"UTF-8":"ACP",(unsigned long)attr_error);
        if (used<0) return;
        for (j=0;j<len;++j) {
            n=sprintf_s(line+used,sizeof(line)-(size_t)used," %04X",(unsigned)candidate[j]);
            if (n<0) return;
            used+=n;
        }
        sprintf_s(line+used,sizeof(line)-(size_t)used,"\r\n");
        trace(line);
    }
}
/* Validate every path component, including apparently valid direct paths.
   Match each component by the Windows best-fit conversion used by
   legacy applications. Never select among multiple matching entries.
   Accept absolute drive paths and ordinary UNC paths.
   UNC server/share must be intact; never enumerate alternate shares. */
static int recover_ansi_path(const char *path, wchar_t *wide, unsigned capacity) {
    wchar_t result[1024], pattern[1024], chosen[1024];
    wchar_t requested[1024], projected[1024];
    char encoded[4096];
    const char *part, *end;
    unsigned used=3, length, matches, scanned, chosen_length;
    WIN32_FIND_DATAW data;
    HANDLE search;
    DWORD enumeration_error;
    int final, n;
    if (!path || strlen(path)<4) return 0;
    if (((path[0]>='A' && path[0]<='Z') ||
         (path[0]>='a' && path[0]<='z')) && path[1]==':' && path[2]=='\\') {
        result[0]=(wchar_t)(unsigned char)path[0]; result[1]=L':';
        result[2]=L'\\'; result[3]=0;
        part=path+3;
    } else if (path[0]=='\\' && path[1]=='\\') {
        const char *server=path+2, *share, *root_end;
        /* Reject device/extended namespaces and malformed UNC roots. */
        if (*server=='?' || *server=='.' || *server=='\\') return 0;
        end=strchr(server,'\\');
        if (!end || end==server) return 0;
        share=end+1;
        root_end=strchr(share,'\\');
        if (!root_end || root_end==share || !root_end[1]) return 0;
        if ((root_end-share==1 && share[0]=='.') ||
            (root_end-share==2 && share[0]=='.' && share[1]=='.')) return 0;
        length=(unsigned)(root_end-path+1);
        if (length>=1024 || memchr(path,'?',length) ||
            memchr(path,'*',length) || memchr(path,':',length) ||
            memchr(path,'/',length)) return 0;
        n=MultiByteToWideChar(CP_ACP,MB_ERR_INVALID_CHARS,path,(int)length,result,1023);
        if (n<=0 || n>=1023) return 0;
        used=(unsigned)n; result[used]=0;
        part=root_end+1;
        trace("Unicode recovery UNC root\r\n");
    } else return 0;
    while (*part) {
        end=strchr(part,'\\'); final=(end==NULL);
        if (final) end=part+strlen(part);
        if (end-part<=0 || end-part>=1024) return 0;
        length=(unsigned)(end-part);
        n=MultiByteToWideChar(CP_ACP,MB_ERR_INVALID_CHARS,part,(int)length,requested,1023);
        if (n<=0) return 0;
        requested[n]=0;
        if (memchr(part,':',length) || memchr(part,'/',length) ||
            memchr(part,'*',length)) return 0;
        if ((length==1 && part[0]=='.') || (length==2 && part[0]=='.' && part[1]=='.')) return 0;
        if (used+2>=1024) return 0;
        memcpy(pattern,result,used*sizeof(wchar_t));
        pattern[used]=L'*'; pattern[used+1]=0;
        search=FindFirstFileW(pattern,&data);
        if (search==INVALID_HANDLE_VALUE) {
            trace("Unicode recovery directory enumeration failed\r\n"); return 0;
        }
        matches=0; scanned=0;
        do {
            if (++scanned>100000u) { FindClose(search); trace("Unicode recovery scan limit; refusing path\r\n"); return 0; }
            if (lstrcmpW(data.cFileName,L".")==0 || lstrcmpW(data.cFileName,L"..")==0) continue;
            if (!final && !(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            if (final && (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            n=WideCharToMultiByte(CP_ACP,0,data.cFileName,-1,encoded,sizeof(encoded),NULL,NULL);
            if (n<=0) { FindClose(search); trace("Unicode projection failed; refusing path\r\n"); return 0; }
            /* Include case-insensitive collisions, not only byte-identical names. */
            n=MultiByteToWideChar(CP_ACP,MB_ERR_INVALID_CHARS,encoded,-1,projected,1024);
            if (!n) { FindClose(search); return 0; }
            n=CompareStringOrdinal(requested,-1,projected,-1,TRUE);
            if (!n) { FindClose(search); return 0; }
            if (n!=CSTR_EQUAL) continue;
            if (++matches>1) {
                FindClose(search); trace("Unicode recovery ambiguous; refusing path\r\n"); return 0;
            }
            lstrcpyW(chosen,data.cFileName);
        } while (FindNextFileW(search,&data));
        enumeration_error=GetLastError(); FindClose(search);
        if (enumeration_error!=ERROR_NO_MORE_FILES) {
            trace("Unicode recovery incomplete enumeration\r\n"); return 0;
        }
        if (matches!=1) { trace("Unicode recovery no matching component\r\n"); return 0; }
        chosen_length=(unsigned)lstrlenW(chosen);
        if (used+chosen_length+2>1024) return 0;
        memcpy(result+used,chosen,chosen_length*sizeof(wchar_t)); used+=chosen_length;
        if (final) {
            result[used]=0;
            if (used>=capacity) return 0;
            lstrcpyW(wide,result); return 1;
        }
        result[used++]=L'\\'; result[used]=0; part=end+1;
    }
    return 0;
}
static int get_pdf(const char *path, PdfiumImage *im, int render) {
    wchar_t wide[1024], dll_path[1024]; int ok;
    HANDLE file;
    const char *failure=NULL;
    unsigned long error_code=0;
    char error_line[256];
    BY_HANDLE_FILE_INFORMATION before, after;
    int cacheable;
    unsigned i, slot = CACHE_COUNT;
    LARGE_INTEGER started, finished, frequency;
    int timer_ready=0;
    if (!resolve_pdfium_path(dll_path, 1024)) { trace("PDFium path resolution failed\r\n"); return 0; }
    if (!MultiByteToWideChar(CP_ACP,MB_ERR_INVALID_CHARS,path,-1,wide,1024)) {
        DWORD error=GetLastError();
        trace_filename_failure(path,error); return 0;
    }
    AcquireSRWLockExclusive(&pdfium_lock);
    ensure_config();
    /* Even a successful direct open may be the wrong document if a lossy
       ANSI name collides with an existing real name. Verify uniqueness first.
       Fail closed if enumeration is incomplete or the path is unsupported. */
    {
        wchar_t verified[1024];
        if (!recover_ansi_path(path,verified,1024)) {
            trace("Path verification failed; refusing PDF\r\n");
            ReleaseSRWLockExclusive(&pdfium_lock); return 0;
        }
        if (lstrcmpW(wide,verified)!=0) trace("Unicode filename recovered\r\n");
        lstrcpyW(wide,verified);
    }
    file=CreateFileW(wide,GENERIC_READ,FILE_SHARE_READ,NULL,
                     OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if (file==INVALID_HANDLE_VALUE) {
        DWORD error=GetLastError();
        trace("Verified path open failed\r\n");
        trace_filename_failure(path,error);
        ReleaseSRWLockExclusive(&pdfium_lock); return 0;
    }
    if (GetFileType(file)!=FILE_TYPE_DISK) {
        trace("Not a disk file; refusing PDF\r\n");
        CloseHandle(file); ReleaseSRWLockExclusive(&pdfium_lock); return 0;
    }
    cacheable =
                GetFileInformationByHandle(file, &before) &&
                GetFileType(file) == FILE_TYPE_DISK &&
                (before.nFileIndexHigh || before.nFileIndexLow);
    if (cacheable) {
        for (i=0; i<CACHE_COUNT; ++i) {
            if (!dimensions_cache[i].valid ||
                lstrcmpW(wide, dimensions_cache[i].path) != 0) continue;
            slot = i;
            if (!same_stamp(&before, &dimensions_cache[i].stamp)) {
                dimensions_cache[i].valid = 0;
                break;
            }
            if (!render) {
                ZeroMemory(im, sizeof(*im));
                im->width = dimensions_cache[i].width;
                im->height = dimensions_cache[i].height;
                CloseHandle(file);
                ReleaseSRWLockExclusive(&pdfium_lock);
                trace("dimensions cache hit\r\n");
                return 1;
            }
            break;
        }
    }
    if (slot != CACHE_COUNT) dimensions_cache[slot].valid = 0;
    trace(render ? "PDFium render\r\n" : "dimensions cache miss\r\n");
    trace("PDFium custom file access\r\n");
    if (logging_enabled && QueryPerformanceFrequency(&frequency) && frequency.QuadPart>0)
        timer_ready=QueryPerformanceCounter(&started)!=0;
    ok = render ? pdfium_render_first_page(dll_path,file,configured_max_dim,configured_antialiasing,im,&failure,&error_code)
                : pdfium_measure_first_page(dll_path,file,configured_max_dim,im,&failure,&error_code);
    if (logging_enabled) {
        if (timer_ready && QueryPerformanceCounter(&finished) && finished.QuadPart>=started.QuadPart) {
            double elapsed_ms=1000.0*(double)(finished.QuadPart-started.QuadPart)/(double)frequency.QuadPart;
            sprintf_s(error_line,sizeof(error_line),"PDFium %s: %.3f ms; success=%d\r\n",
                      render?"render":"measure",elapsed_ms,ok);
        } else {
            sprintf_s(error_line,sizeof(error_line),"PDFium %s: timer unavailable; success=%d\r\n",
                      render?"render":"measure",ok);
        }
        trace(error_line);
    }
    if (ok && cacheable && GetFileInformationByHandle(file, &after) &&
        same_stamp(&before, &after)) {
        if (slot == CACHE_COUNT) {
            slot = cache_next;
            cache_next = (cache_next + 1u) % CACHE_COUNT;
        }
        dimensions_cache[slot].stamp = after;
        lstrcpyW(dimensions_cache[slot].path, wide);
        dimensions_cache[slot].width = im->width;
        dimensions_cache[slot].height = im->height;
        dimensions_cache[slot].valid = 1;
    }
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    ReleaseSRWLockExclusive(&pdfium_lock);
    if (!ok) {
        sprintf_s(error_line,sizeof(error_line),"PDFium operation failed: %s; code=%lu\r\n",failure?failure:"unknown",error_code);
        trace(error_line);
    }
    return ok;
}
static void put32(void *ctx, unsigned offset, uint32_t value) {
    /* x86 host context uses DWORD fields at these aligned offsets. */
    *(uint32_t *)((unsigned char *)ctx+offset)=value;
}
static int is_supported_file(const void *arg) {
    const char *p=(const char *)arg;
    unsigned n=0;
    if (!p) return 0;
    __try {
        while(n<32768u && p[n]) ++n;
        if(n<4 || n==32768u) return 0;
        return lstrcmpiA(p+n-4,".pdf")==0;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static int __stdcall probe_get_info(void *a, void *b) {
    PdfiumImage im;
    ensure_config();
    trace("get_info entered\r\n");
    if (!is_supported_file(a) || !b) { trace("get_info skipped (not a .pdf file or null context)\r\n"); return 0; }
    if (!get_pdf((const char *)a,&im,0)) return 0;
    put32(b,0x00,0); put32(b,0x04,4); put32(b,0x08,1);
    put32(b,0x10,1); put32(b,0x14,im.width); put32(b,0x18,im.height);
    put32(b,0x1c,PPM); put32(b,0x20,PPM); put32(b,0x24,8);
    /* The IPP info callback copies a description at +0x28. */
    lstrcpyA((char *)b+0x28,"PDFium first page");
    trace("get_info returning 1 (PDF dimensions)\r\n"); return 1;
}
typedef void * (__stdcall *HostAlloc)(uint32_t);
static int __stdcall probe_load(void *a, void *b, void *c) {
    unsigned char *pixels; unsigned x,y,stride; HostAlloc alloc; PdfiumImage im;
    (void)b;
    ensure_config();
    trace("load entered\r\n");
    if (!is_supported_file(a) || !c || !host_callbacks[0]) { trace("load skipped (filename/context/allocator)\r\n"); return 0; }
    /* Do not replace any existing host image or auxiliary buffer. */
    if (*(uint32_t *)((unsigned char *)c+0x434) || *(uint32_t *)((unsigned char *)c+0x438)) {
        trace("load skipped (existing buffer)\r\n"); return 0;
    }
    if (!get_pdf((const char *)a,&im,1)) return 0;
    stride=(im.width*3u+3u)&~3u;
    alloc=(HostAlloc)(uintptr_t)host_callbacks[0];
    trace("calling host allocator\r\n");
    pixels=(unsigned char *)alloc(im.height*stride);
    if (!pixels) { trace("allocation failed\r\n"); pdfium_image_free(&im); return 0; }
    trace("host allocation succeeded\r\n");
    /* Windows BMP convention: BGR, bottom row first. */
    for(y=0;y<im.height;++y) {
        unsigned char *row=pixels+(im.height-1-y)*stride;
        const unsigned char *src=im.bgra+y*im.stride;
        for(x=0;x<im.width;++x) {
            row[x*3]=src[x*4]; row[x*3+1]=src[x*4+1]; row[x*3+2]=src[x*4+2];
        }
        for(x=im.width*3;x<stride;++x) row[x]=0;
    }
    put32(c,0x00,0); put32(c,0x04,4); put32(c,0x08,1);
    put32(c,0x14,im.width); put32(c,0x18,im.height); put32(c,0x1c,stride);
    put32(c,0x20,PPM); put32(c,0x24,PPM); put32(c,0x28,8);
    put32(c,0x434,(uint32_t)(uintptr_t)pixels);
    pdfium_image_free(&im);
    trace("load returning 1 (PDFium 24-bit BGR bottom-up)\r\n"); return 1;
}
__declspec(dllexport) int __stdcall PI_PluginInfo(const void *host_table,
                                                 TPPluginRegistration *out) {
    unsigned i;
    const uint32_t *src = (const uint32_t *)host_table;
    ensure_config();
    trace("PI_PluginInfo entered\r\n");
    if (!src || !out) { trace("NULL argument; returning 0\r\n"); return 0; }
    for (i=0; i<0x48; ++i) host_callbacks[i]=src[i];
    trace("Host table copied\r\n");
    out->interface_version=0x00010004;
    out->flags=0;
    out->display_name="PDFium PDF Loader";
    out->extensions=".pdf";
    out->version_text="1.0";
    out->get_info=(void *)probe_get_info;
    out->load=(void *)probe_load;
    out->options=NULL;
    trace("Registration populated; returning 1\r\n");
    return 1;
}
/* Explicitly match plug_ipp.tpp's second export name without replacing CRT entrypoint. */
int __stdcall TPProbeExportedDllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) {
    (void)instance; (void)reason; (void)reserved;
    return 1;
}
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) {
    (void)instance; (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) plugin_module = instance;
    return TRUE;
}
