# Traverse Computation v3 (Node.js GUI + C++17 Backend)

A clean, simple, offline-first cross-platform surveying traverse computation application built with a **Node.js / Web GUI** (`Electron` on Desktop, `WebView + JNI` on Android) powered by a shared **C++17 calculation & storage backend**.

## Key Features
- **Clean, Simple UI (Light / Dark / System Theme)**: Minimal 5-tab layout (`1. Observations`, `2. Form`, `3. 18 Steps`, `4. Plot & Coords`, `5. Checks & Tools`).
- **Any-Station Bearing Calculation**: Enter a known bearing directly inside the **station table** on **any station row** (DMS, DD, or Quadrant Bearing) — all remaining station bearings are computed automatically (forward & backward).
- **15 Comprehensive Traverse Checks (`PASS` / `WARN` / `FAIL` / `INFO`)**:
  - Input & geometry validation, angle convention & winding orientation, observed vs theoretical angular sum, `a × √n` angular misclosure tolerance, exact adjusted angular sum, forward/backward bearing propagation consistency, fore vs back bearing (`180°`) check, bearing loop closure & extra known-bearing check, raw latitude & departure sums, linear misclosure & `1:N` relative precision (1st/2nd/3rd order), Bowditch/Transit correction balance, adjusted latitude & departure closure, controlled rounding consistency, coordinate closure, and Shoelace vs DMD area cross-check + polygon self-intersection detection.
- **Dual Engines**: Switch seamlessly between **Legacy / Classic Version** (preserved baseline `7831ffc` C++ math) and **New / Advanced Version** (Closed-loop, Link, Open traverses; Whole-second remainder & Decimal-second equal angular adjustment; Meters & Feet; Direct Bearings/Azimuths) without losing data.
- **Editable Form**: Editable headers/footers, cell locking, add/remove rows, undo/redo, vector PDF export (A4/A3, Portrait/Landscape), Print, and `.xlsx` export.
- **Offline JSON Persistence (No SQLite / No Database)**: Atomic JSON writes with `.bak` crash recovery, workspace/scroll/theme restoration, searchable history, and validated full JSON backup/restore.
- **Import / Export**: Multi-sheet `.xlsx`, `.xls` (BIFF8/XML/text), and `.csv` import wizard with auto/manual column mapping, invalid-row highlighting, and inline editing.

## Build Instructions

### C++17 Backend & Automated Tests
```bash
cmake -B build-cpp -DCMAKE_BUILD_TYPE=Release
cmake --build build-cpp -j$(nproc)
ctest --test-dir build-cpp --output-on-failure
```

### Desktop (Linux AppImage / Windows EXE via Electron)
```bash
mkdir -p desktop/bin/linux && cp build-cpp/traverse_backend desktop/bin/linux/
cd desktop && npm install && npm run test:rpc
npm run build:linux   # or npm run build:win on Windows
```

### Android (Multi-ABI APK via Gradle + NDK CMake)
```bash
cd android_app && ./gradlew assembleRelease
```
