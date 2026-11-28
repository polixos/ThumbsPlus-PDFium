param([Parameter(Mandatory=$true)][string]$PdfiumDll, [Parameter(Mandatory=$true)][string]$UpstreamRelease)
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
$plugin=Join-Path $root 'plug_pdfium.tpp'
function Assert-X86([string]$Path) {
  $r=[IO.BinaryReader]::new([IO.File]::OpenRead($Path))
  try {
    if ($r.ReadUInt16() -ne 0x5a4d) { throw "Not a PE file: $Path" }
    $r.BaseStream.Position=60; $offset=$r.ReadInt32(); $r.BaseStream.Position=$offset
    if ($r.ReadUInt32() -ne 0x4550 -or $r.ReadUInt16() -ne 0x14c) { throw "Not x86 PE: $Path" }
  } finally { $r.Dispose() }
}
Assert-X86 $plugin
Assert-X86 $PdfiumDll
$out=Join-Path $root 'release-local-1.0'
if (Test-Path $out) { throw 'Output folder already exists; move it aside first.' }
New-Item -ItemType Directory -Path $out | Out-Null
foreach ($name in @('plug_pdfium.tpp','pdfium.ini','START_HERE.txt','INSTALL.txt','README.txt','DISTRIBUTION.txt','HISTORY.txt','RELEASE_CHECKLIST.txt','TESTING.txt','LICENSE.txt','CREDITS.txt')) { Copy-Item (Join-Path $root $name) $out }
@("Upstream PDFium release: $UpstreamRelease", "PDFium DLL SHA256: $((Get-FileHash -LiteralPath $PdfiumDll -Algorithm SHA256).Hash)", "Plugin SHA256: $((Get-FileHash -LiteralPath $plugin -Algorithm SHA256).Hash)", 'PDFium DLL not bundled. Public distribution requires licensing review and notices.') | Set-Content (Join-Path $out 'BUILD_INFO.txt')
Compress-Archive -Path (Join-Path $out '*') -DestinationPath (Join-Path $root 'pdfium-loader-1.0-local.zip')
