<img src="assets/logo.png" width="320" alt="PDFium PDF Loader logo">

# PDFium PDF Loader for ThumbsPlus 10

**Version 1.0 | Windows x86 | MIT-licensed plugin**

*Keeping ThumbsPlus alive.*

An independent community plugin that enables full-color PDF thumbnails and first-page previews in ThumbsPlus 10 using PDFium. No official affiliation with Cerious Software is implied.

## Download

Open the repository's **Releases** section and select **v1.0.0**. Download `PDFium-Loader-1.0-x86.zip` (not the automatically generated source archive). The release is intended for an existing, licensed 32-bit ThumbsPlus 10 installation.

## Features

- Full-color, first-page PDF rendering using PDFium.
- Configurable maximum dimension (256–3200 pixels) and antialiasing.
- Best-effort recovery of international filenames on local and ordinary UNC paths.
- Refusal of detected ambiguous filename matches.
- Optional diagnostic logging and coexistence with the existing Ghostscript EPS loader.

## Installation

1. Close ThumbsPlus 10 and extract the release archive into a writable folder.
2. Locate the actual `Bin` directory containing `Thumbs10.exe`. Back up any existing plugin, DLL and INI of the same names outside that directory; record the existing PDF association.
3. Copy `plug_pdfium.tpp`, `pdfium.dll` and `pdfium.ini` into `Bin`. Keep the original Ghostscript plugin intact. Do not install duplicate or experimental loaders.
4. Restart ThumbsPlus 10. In **Options > Preferences > File Types** (file type configuration), edit `pdf`, choose **Cerious Plug-in** and select **PDFium PDF Loader**. If needed, use the application's plug-in discovery option. Leave EPS settings alone.
5. Regenerate a PDF thumbnail and check the preview against the actual PDF.

See [INSTALL.txt](INSTALL.txt) for rollback and [README.txt](README.txt) for technical details.

## Configuration

Edit `pdfium.ini` with the application closed and restart after changes.

```ini
[Rendering]
MaxDimension=1600
Antialiasing=1

[Diagnostics]
Logging=0
```

Logs may contain confidential paths, including encoded filenames; review them before sharing.

## Known limitations and security

First page only. Password-required PDFs cannot be unlocked by the plugin. The custom document access interface has a size limit of 4 GiB minus one byte. Filename recovery is heuristic, not full Unicode support; ANSI conversion can lose information irreversibly. Detected collisions and incomplete scans are rejected, but this cannot guarantee correct identity. Directory enumeration can be slower on large directories and shares, and requires listing permission. Ordinary absolute drive and UNC paths are supported; some aliases and extended/device paths are not. Do not rely on thumbnails for identity-critical work.

PDFium runs inside the application, without a sandbox. Use trusted PDFs and keep the rendering library maintained. The supplied binaries are not code-signed; no independent security audit or malware scan is claimed.

## Testing and building

Version 1.0 (development build 22) was reported working on the project initiator's Windows installation. The preceding RC2 underwent local and network stress testing; broader independent compatibility testing is welcome. See [TESTING.txt](TESTING.txt).

For development, use the Visual Studio 2026 x86 Native Tools Command Prompt and run `build_x86.bat`. The tested PDFium runtime is version 158.0.8125.0, from [bblanchon/pdfium-binaries](https://github.com/bblanchon/pdfium-binaries/releases/tag/chromium%2F8125). Use x86, not x64.

## License and credits

Original plugin code and documentation: [MIT](LICENSE.txt), to the extent of the contributors' rights. PDFium and its dependencies retain their own licenses and notices. No proprietary ThumbsPlus executables or original plugins are distributed. See [DISTRIBUTION.txt](DISTRIBUTION.txt) and [CREDITS.txt](CREDITS.txt).

## In memory of Phillip Crews

*Creator of ThumbsPlus and founder of Cerious Software.*

This plugin is dedicated to Phillip Crews, whose engineering, vision and dedication created a remarkable piece of software that continues to serve its loyal users decades later.

Although its creator is no longer with us, his work lives on.

With gratitude and respect, this project is our small contribution to preserving his legacy.

**Keeping ThumbsPlus alive.**
