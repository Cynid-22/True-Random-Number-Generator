# Security Policy

## Supported Versions

| Version | Supported |
|---------|-----------|
| Latest  | Yes       |

## Reporting a Vulnerability

If you discover a security vulnerability in this project, **please do not open a public issue**.

Instead, report it privately:

1. **Email**: [macaw-karma-crouch@duck.com](mailto:macaw-karma-crouch@duck.com)
2. **GitHub**: Use [Security Advisories](https://github.com/Cynid-22/True-Random-Number-Generator/security/advisories/new) to report privately

### What to Include

- Description of the vulnerability
- Steps to reproduce
- Potential impact
- Suggested fix (if any)

### Response Timeline

- **Acknowledgment**: Within 48 hours
- **Assessment**: Within 1 week
- **Fix**: Depends on severity (critical issues prioritized)

## Security Architecture

This application implements the following security measures:

### Cryptographic Generator
- **HMAC_DRBG (SHA-512)** from NIST SP 800-90A Rev. 1, 256-bit security strength: created from the first 512 credited bits collected (or from 512 reserve bits if the ticked sources hold less), reseeded at every generation (with any new data meant for it) and every 64 MiB during long outputs, state rewritten after every request of at most 64 KiB
- **SHA-512** (FIPS 180-4) and **HMAC-SHA-512** (FIPS 198-1) underneath it; no table lookups, so no cache-timing leak
- **Self-tests at launch**: SHA-512, HMAC-SHA-512 (RFC 4231), HMAC_DRBG (NIST CAVP vectors) and the Toeplitz extractor (vectors from an independent reference computation) are checked against known answers; if one fails, generating is turned off
- Windows' random generator (BCryptGenRandom) adds 64 bytes every time the generator is created or reseeded. They are uncredited: never counted as entropy, so they can only add to the output's unpredictability and never prop up a claim. If Windows can't supply them, generation continues without them
- The generator's state is kept in locked memory and wiped on Clear, logoff and exit; a generation works on a copy that replaces it only when the generation succeeds
- The statistical results in [docs/validation_results.md](docs/validation_results.md) are from the earlier quad-layer pipeline (ChaCha20, AES-256) and have not been rerun for HMAC_DRBG yet

### True Random Reserve
- After the generator's first 512 credited bits, each source's data is condensed into a reserve by a **Toeplitz extractor** (universal hashing, no hash function): every 640 credited bits of one source become 512 reserve bits, within 2^-65 of uniform (averaged over the extractor's seed) by the leftover hash lemma if the credit holds. The bound, the extractor's public seed (257 NIST Randomness Beacon pulses) and the rules are in [docs/stochastic_models.md](docs/stochastic_models.md#the-true-random-reserve)
- **TRUE RANDOM** outputs are reserve bits XOR HMAC_DRBG output (NIST SP 800-90C RBG3(XOR)), only when the reserve covers every byte the output draws; otherwise the output is HMAC_DRBG alone. There is never a partly covered output
- Data that seeds the generator never goes into the reserve, and reserve bits used for an XOR are never used to seed the generator (SP 800-90C 6.4.2). If the ticked sources hold less than 512 bits for the generator when it is created, it is seeded with 512 reserve bits that are then never used for an XOR. During TRUE RANDOM outputs the generator is reseeded with 256 reserve bits after every 16 KiB it produces
- Used reserve bits are wiped and never handed out again; a cancelled or failed generation uses none up
- If a source fails a health test, the chunk it was filling is wiped and dropped, so its data no longer reaches the reserve (AIS 31 total-failure reaction)
- The extractor processes every input bit the same way, without branches on the data, so its timing and memory accesses depend only on the input's length
- The reserve is kept in locked memory and wiped on Clear, logoff and exit

### Memory Security
- Collected entropy data, the seed material and the generator's state use an allocator that locks their pages in RAM (`VirtualLock`, best effort: the process asks for a 128 MB minimum working set, and larger pools can still be paged) and wipes every block when it is freed, including the old blocks a growing buffer leaves behind
- Dear ImGui's memory is wiped when freed, and Clear, Clear List, leaving One-Time Pad, logoff and exit wipe ImGui's copies of typed text (edit buffer, undo history, deactivated copy, and the scratch buffer a copy goes through)
- Output buffers, keys and the pool are wiped with `SecureZeroMemory`; outputs are built in buffers sized before they are filled, so no smaller copy is left behind when one grows; the generation thread works on a snapshot of the settings that is wiped when it ends
- Logoff and shutdown (`WM_ENDSESSION`) wipe the pool, outputs, an open QR code, One-Time Pad message, list box, list weights and clipboard; a generation that finishes after Cancel, logoff or shutdown is wiped instead of shown, so it can't bring an output or a list back
- System DLLs load from System32 only (`SetDefaultDllDirectories`; d3d11, d3dcompiler, dwmapi and bcrypt are loaded at run time from System32; gamepad support is compiled out), so a DLL placed next to the exe is not loaded
- System fonts are read from the Fonts folder of the Windows folder that Windows reports (`GetSystemWindowsDirectoryW`), never from a fixed `C:\Windows` path that another user could create when Windows is on another drive

### Text Inputs
- TRNG has no database, shell or script engine, so nothing typed into it is ever run as a query, a command or code
- Typed text is drawn as plain text: it is never used as a format string or as a widget label or ID
- Every text box writes into a fixed-size buffer (list box and One-Time Pad message 1 MiB, separators 15 bytes), and the one-line boxes reject control characters such as line breaks
- In .csv exports, items starting with `=`, `+`, `-`, `@`, a tab or a carriage return get a leading `'`, so spreadsheets show them as text instead of running them as formulas. This covers list items and generated text; only Integer items, which are plain numbers, keep a leading `-`. .json escapes quotes, backslashes and control characters
- Sorting a list uses a strict total order, so no crafted list can make the sort misbehave

### Thread Safety
- Collector flags and levels shared between threads are `std::atomic`; collected samples, the entropy pool and a finished generation's result are behind a `std::mutex`
- Collectors start and stop with an atomic `exchange()`, so a second start or stop does nothing
- A generation runs on its own thread with a copy of the settings, and works on a copy of the pool's generator and reserve

### Logging
- TRNG has no logging: no entropy values, timing data, seeds, keys or output reach a log file, the console or the debugger output

### Release Integrity
- The release build runs in a job that can only read the repository: every Action is pinned to a full commit SHA, the checkout keeps no token, MSYS2 is not upgraded or restored from a cache, and Dependabot proposes updates to the pins
- The compiler and every package it needs come from fixed package files listed in [ci/msys2-toolchain.lock](ci/msys2-toolchain.lock) with their SHA-256; a file that does not match, or any compiler package not in the list, stops the release. `ci/update_msys2_toolchain_lock.py` moves the list to newer versions
- The release tag must have the form `v1.2.3`; any other tag stops the release before the build
- The same job runs the regression tests (`build_tests.sh`) before it builds `TRNG.exe`; a failing test stops the release
- Those tests check the words of every embedded word list against a fixed SHA-512, so a changed, added, removed or reordered word stops the release. TRNG does not check its own files at startup
- The release build uses `-fstack-protector-strong`, `-D_FORTIFY_SOURCE=2` and the ASLR (high-entropy), DEP linker flags
- Dear ImGui is vendored from its `v1.92.6` tag; the two local changes (System32-only DLL loading) are listed in [external/imgui/README-TRNG.md](external/imgui/README-TRNG.md)
- The build job records the compiler, linker and resource compiler versions and every installed MSYS2 package in `TRNG-toolchain.txt`, so a change in the toolchain between releases is visible
- A second job, which runs no build tools, uploads `TRNG.exe` with `TRNG.exe.sha256`, `TRNG-toolchain.txt` and a GitHub build provenance attestation for both files. To check a download, see [Verifying a Download](README.md#verifying-a-download)

## Known Limitations

- **Screen capture**: The window is kept out of screenshots, screen recordings, screen sharing and Windows Recall unless **Options > Allow Screen Capture** is ticked. A camera pointed at the screen, or a program with administrator rights, can still see it. Windows before 10 version 2004 show the window as black instead of leaving it out
- **Clipboard**: Copied output, and text copied or cut from TRNG's own text boxes such as the One-Time Pad message, is excluded from Windows clipboard history and cloud sync and cleared after 60 seconds or at exit, but the copy Windows keeps until then cannot be wiped by the application (OS limitation)
- **QR code**: QR Code shows an item to a phone camera without the clipboard. It is drawn in the same capture-protected window, closes when TRNG loses focus or is minimized, and its data is wiped on close. Any other camera that can see the screen can read it too
- **Memory locking**: Outputs, One-Time Pad keys and messages, and the list box are wiped but not locked in RAM, so they can reach the pagefile
- **Entropy Estimation**: Each source is credited conservatively (at most 1 or 2 bits per timing or movement sample, 8 bits per 64 microphone LSBs) and runs the SP 800-90B repetition count and adaptive proportion health tests. The caps sit below the min-entropy an SP 800-90B assessment of raw samples measured, but on one laptop only ([Measured Source Entropy](README.md#measured-source-entropy-nist-sp-800-90b)); other hardware can measure differently
