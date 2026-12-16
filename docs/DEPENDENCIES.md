# Component review • 16 December 2026

AuraBar uses MSVC C++20, a static CRT, the Windows SDK and inbox APIs. The build also compiles two small source dependencies for offline file operations. Neither runs a service or needs a separate runtime download.

| Component | Purpose and provenance | Checks |
|---|---|---|
| zlib 1.4 | ZIP Deflate and CRC. Selected sources from [upstream zlib](https://zlib.net/), no gz file APIs or minizip. | The source tarball SHA-256 matched 02dd159783677a749c04adbdd02b55b8a2bcc7e054f51b76b549199a916ad584. Reviewed the [release security notes](https://zlib.net/). Included zlib-LICENSE.txt. |
| Project Nayuki QR Code generator v1.8.0 | QR matrix generation. [Upstream C++ files](https://github.com/nayuki/QR-Code-generator/tree/v1.8.0/cpp). | Verified the Git blob hashes for cpp and hpp as 0957b79bfe4aac6b9fd8dfb8613f80fe9a112b73 and 944898264f6ceab5219e7fc288bd487d7178ad14. Included QR-LICENSE.txt. |
| Windows components | Shell, Search, WIC, Direct2D, DirectWrite, DWM, Core Audio, WMI, PDF, WARP, Security Center, counters, DPAPI and WinRT. | Rely on Windows servicing. Test host has two graphics adapters. Native PDF export uses an explicit WARP device following a crash in the system default rendering path. |
| Inno Setup 6 | Per-user setup, build time only | License included in docs. Setup and application unsigned. |

Source and license verification are limited checks. No independent code audit, CVE database sweep of the host, red team exercise, full ZIP fuzz campaign, malware certification or signing took place. Recheck third-party advisories before publishing. Never open untrusted output just because it was extracted successfully.
