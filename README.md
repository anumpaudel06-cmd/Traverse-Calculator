# Traverse Calculator v3 (C++17 + Qt 6 + CMake)

A cross-platform, offline-first surveying traverse calculation application built in **C++17**, **Qt 6**, and **CMake** for **Windows**, **Android**, and **Linux**.

## Architecture

- **`native/`**: Preserved baseline C++17 calculation core (`traverse_core.h` / `traverse_core.cpp`) from commit `7831ffc66b4dac911d7728f575d8671dcabd39c1`, used in **Legacy / Classic Version** mode.
- **`src/core/`**: Pure C++17 calculation engine (zero UI/Qt dependencies):
  - `AdvancedEngine`: Closed-loop, Link, and Open traverses; Interior, Exterior, Deflection, Direct Bearing, and Direct Azimuth inputs; DMS & Decimal-Degree modes; Meters & Feet; Whole-second deterministic remainder distribution and exact decimal-second adjustment; editable `a * sqrt(n)` tolerance; Bowditch & Transit adjustment; controlled balance rounding; shoelace area; closing-line bearing & distance; 9-point Global Self-Check diagnostics.
  - `LegacyAdapter`: Wraps `native/traverse_core.cpp` directly with zero math changes.
  - `AngleUtils` & `UnitConverter`: DMS/DD/WCB/QB/Azimuth/Radians/Gradians parsing and formatting, plus Metric/Imperial distance & area conversions.
- **`src/io/`**: File-based local persistence and document I/O (**Zero SQLite / Zero databases**):
  - `JsonStorage`: Atomic `QSaveFile` JSON writes, `.bak` crash recovery, workspace state restoration, searchable history, and validated full JSON backup/restore.
  - `SpreadsheetIo`: Multi-sheet `.xlsx` import/export (via vendored MIT `miniz`), binary BIFF8/XML/text `.xls` import, `.csv` import/export, and downloadable `.xlsx` template.
  - `FormPdfExporter`: Real vector PDF generation (`QPdfWriter` + `QPainter`) and printing with A4/A3 and Portrait/Landscape support.
- **`src/ui/`**: Responsive Qt 6 Widgets interface with System/Light/Dark themes, Legacy/Advanced switcher, Editable Form, 18-step calculation breakdown, interactive Plot, Global Self-Check panel, Coordinate list, Side-by-side comparison, Bearing/Unit converters, and Import Wizard.

## Build Instructions

### Linux (Desktop & AppImage)
```bash
sudo apt-get install build-essential cmake ninja-build qt6-base-dev qt6-tools-dev libgl1-mesa-dev
cmake -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux -j$(nproc)
ctest --test-dir build-linux --output-on-failure
./build-linux/traverse_calculator
```

### Windows (MSVC + Qt 6)
```powershell
cmake -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-win --parallel
ctest --test-dir build-win --output-on-failure
windeployqt --release --no-translations build-win/traverse_calculator.exe
```

### Android (APK via Qt 6 `qt-cmake`)
```bash
$QT_ANDROID/bin/qt-cmake -S . -B build-android -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DQT_HOST_PATH=$QT_HOST \
  -DANDROID_SDK_ROOT=$ANDROID_HOME \
  -DANDROID_NDK_ROOT=$ANDROID_NDK_ROOT \
  -DANDROID_ABI=arm64-v8a \
  -DBUILD_TESTS=OFF
cmake --build build-android --parallel
cmake --build build-android --target apk
```

## Implemented Feature Checklist

- [x] Pure C++17 shared calculation engine separate from UI
- [x] Legacy / Classic Version preserving baseline `7831ffc` math & New / Advanced Version switcher
- [x] Closed-loop, Link, and Open traverses
- [x] Interior, Exterior, Deflection, Direct Bearing, and Direct Azimuth inputs
- [x] DMS & Decimal-Degree input, Whole-second remainder & Decimal-second equal angular adjustments
- [x] Meters & Feet units + unit converter
- [x] Bowditch (Compass) and Transit adjustments + controlled rounding balance + shoelace area
- [x] Editable surveying **Form** (headers/footers, cell locking, add/remove rows, copy/paste, undo/redo, PDF A4/A3 Portrait/Landscape, Print, XLSX)
- [x] Offline JSON persistence with atomic `QSaveFile` writes, `.bak` recovery, searchable history, full backup/restore (NO SQLite/DB)
- [x] XLSX / XLS / CSV multi-sheet import wizard with auto-detection, manual mapping, invalid-row highlighting, and inline editing
- [x] Global Self-Check Panel (9 PASS/FAIL/WARNING checks + configurable limits)
- [x] 18 step-by-step calculations, interactive pan/zoom Plot + PNG export, Coordinate list copy, Side-by-side comparison, Bearing & Unit tools
- [x] Automated QtTest suite including the Mandatory 5-Station Test Data
