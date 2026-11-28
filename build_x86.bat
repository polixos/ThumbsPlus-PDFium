@echo off
setlocal
rem Run in x86 Native Tools Command Prompt for VS 2026
cl /nologo /W4 /O2 /LD /MT plug_pdfium.c pdfium_render_core.c /link /OUT:plug_pdfium.tpp /EXPORT:_DllMain@12=_TPProbeExportedDllMain@12
if errorlevel 1 exit /b 1
dumpbin /headers plug_pdfium.tpp | findstr /i "machine"
dumpbin /exports plug_pdfium.tpp
endlocal
