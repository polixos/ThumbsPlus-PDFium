PDFium PDF Loader for ThumbsPlus 10 - 1.0 (development version 22)
Keeping ThumbsPlus alive.

In memory of Phillip Crews, creator of ThumbsPlus and founder of Cerious Software.
This plugin is a small tribute to his engineering, vision and legacy.
His work continues to be appreciated, used and extended.
With gratitude and respect: Keeping ThumbsPlus alive.

Independent plugin; not an official Cerious Software release.
Based on user-tested RC2. Final-identity build reported working on the original test system.

BUILD AND INSTALL
1. Run build_x86.bat in the x86 Native Tools Command Prompt for VS 2026.
2. Close ThumbsPlus 10. Back up the RC1 plug_pdfium.tpp and pdfium.ini outside Bin.
3. Replace plug_pdfium.tpp in Bin. Keep the trusted x86 pdfium.dll, original
   plug_gs.tpp and existing PDF file-type association. Do not keep two loaders.
4. Keep existing pdfium.ini or copy the supplied default. Set Logging=1 for testing.
5. Restart. Follow TESTING.txt. To roll back, close the app and restore RC1 and INI.

CONFIGURATION
[Rendering]
MaxDimension=1600
Antialiasing=1
[Diagnostics]
Logging=0

MaxDimension range: 256-3200; invalid/missing values default to 1600.
Antialiasing=0 disables smoothing; only Logging=1 enables logging.
Restart after changes. Log: %TEMP%\ThumbsPlus10_pdfium_v22.log
Logs can disclose failed paths in hexadecimal; use non-confidential test files.

FILENAME SAFETY
Before opening any PDF, enumerate each path component and compare its Windows
ANSI best-fit projection with the name received from the host. Compare without
case distinctions; reject multiple matches, incomplete scans and unsupported paths.
This includes paths that would otherwise open directly. It prevents selecting
between detected collisions rather than preferring a directly openable file.
The eight-entry dimensions cache, locking, rendering core, native ABI, timing,
portable DLL loading, and final filename are unchanged. No PDFium binary bundled.

LIMITATIONS
Strict checking incurs directory enumeration even for ordinary filenames and
cache hits. It can be slower on large directories or network shares, and fails
if listing permission is unavailable, a component exceeds 1023 bytes, or a
component scan exceeds 100000 entries. Only absolute drive-letter and ordinary
UNC paths are supported; server/share must arrive intact. Device/extended paths
and some legacy aliases may be rejected. ANSI loss is irreversible: uniqueness
under this projection does not establish the original identity. Concurrent file
changes and a different host conversion can still defeat the heuristic. The host
may also confuse filenames in its own database. Do not use for identity-critical
work. Never claim full Unicode support. First page only; custom access limit
ULONG_MAX bytes. Password-required PDFs are not unlocked. No sandbox for PDFium;
use a maintained trusted x86 build and do not assume malformed inputs are safe.

RELEASE GATE
Run TESTING.txt including collision, malformed and encrypted PDF cases. A successful
compile is not proof of correct behavior. Testing on additional installations remains recommended.
See HISTORY.txt and RC1-history.txt for development notes (historical instructions).
