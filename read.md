# MASTER PROJECT PROMPT --- CROSS-PLATFORM TRAVERSE CALCULATION APP

Act as a senior C++ developer, software architect, geomatics engineer,
and UI/UX designer. Rebuild and upgrade the existing Traverse
Calculation application into a complete, accurate, modern, offline-first
application.

## 1. PROJECT RESET

-   Use Git commit `7831ffc66b4dac911d7728f575d8671dcabd39c1` as the
    authoritative starting point.
-   Remove unwanted files and changes introduced after this commit.
-   Rebuild primarily in C++.
-   Preserve every existing working feature from the specified baseline.
-   Never remove functional features, cause regressions, or lose user
    data.
-   Do not rewrite Git history or force-push.

## 2. TECHNOLOGY AND PLATFORMS

Build one cross-platform application for: - Windows - Android - Linux

Preferred technologies: - C++17/20 - Qt 6 - CMake - JSON-based
persistent file storage

Use a shared C++ calculation engine and clean, modular architecture.
Keep calculation logic independent of the UI.

**STRICT REQUIREMENT: DO NOT USE SQLITE OR ANY DATABASE.**

Use lightweight local JSON files or an equivalent file-based caching
system for persistent storage.

## 3. UI/UX DESIGN

Create a minimal, modern, professional, beginner-friendly interface.

-   Dark mode and light mode, including system-default option.
-   Responsive desktop and Android layouts.
-   Simple navigation and readable tables.
-   Clear input fields and understandable error messages.
-   Professional typography and consistent design.
-   Offline-first functionality.
-   Avoid unnecessary animations and complicated interfaces.

## 4. CORE TRAVERSE FEATURES

Support: - Closed-loop, link, and open traverses. - Station names and
point IDs. - Interior, exterior, deflection angles, bearings, and
azimuths. - DMS and decimal-degree input. - Meters and feet. - Starting
coordinates and bearing/azimuth. - Whole-second and decimal-second
precision.

### Angular adjustment

-   Interior theoretical sum: `(n−2) × 180°`.
-   Exterior theoretical sum: `(n+2) × 180°`.
-   Calculate observed sum, theoretical sum, and angular misclosure.
-   Distribute corrections equally.
-   Support exact decimal-second corrections and deterministic
    whole-second remainder distribution.
-   Adjusted angles must sum exactly to the theoretical sum.
-   Editable tolerance: `a × √n`.
-   Display PASS/FAIL.

### Traverse computation

-   Calculate bearings and azimuths.
-   Calculate latitude and departure.
-   Calculate linear misclosure and relative precision (1:N).
-   Calculate closing-line bearing and distance.
-   Support Bowditch (Compass) and Transit adjustment.
-   Calculate corrections, adjusted latitude/departure, and coordinates.
-   Calculate area using the shoelace method.
-   Maintain at least 8 decimal places internally.
-   Round only for display.
-   Validate coordinate closure and residuals.

## 5. EDITABLE FORM

Rename every occurrence of "CTEVT Form" to simply "Form".

Provide a fully editable surveying calculation Form containing: -
Project name, location, date, surveyor, instrument. - Station names. -
Observed angles. - Angular corrections. - Adjusted angles. - Bearings
and distances. - Latitudes and departures. - Latitude and departure
corrections. - Adjusted latitudes and departures. - Coordinates and
remarks.

Support: - Adding/removing rows. - Editable headers and footers. -
Optional cell locking. - Copy/paste. - Undo/redo. - Automatic saving. -
PDF download and printing. - A4/A3 and portrait/landscape. - XLSX
export.

PDF must contain actual Form data, not a screenshot.

## 6. PERSISTENT CACHE AND HISTORY

**Never use SQLite, SQL, or any database.**

Implement a reliable local file-based caching system using JSON or
another lightweight file format.

Requirements: - Continuously auto-save application data. - Restore the
exact previous state after restarting. - Preserve inputs, calculations,
Form edits, projects, history, active tab, scroll position, theme, and
selected version. - Support multiple projects and traverses. - History
with timestamps and summaries. - Open, duplicate, rename, delete, and
search history. - Automatic backup and recovery. - JSON backup and
restore with validation. - Atomic file writes to prevent corruption. -
Safe recovery from interrupted writes or application crashes. - Never
silently overwrite or delete user data. - Keep everything available
offline. - Preserve all cached data when switching versions.

Cache must be persistent across application restarts, not temporary
RAM-only storage.

The New button must show a confirmation dialog before clearing current
work.

## 7. IMPORT AND EXPORT

Support: - XLSX - XLS - CSV

Import functionality: - Automatic column detection. - Multiple-sheet
support. - Preview before import. - Manual column mapping. - DMS and
decimal-degree recognition. - Degree symbols. - Blank rows and extra
columns. - Invalid-row highlighting. - Manual correction of invalid
rows. - Import valid rows without crashing.

Provide: - Downloadable XLSX template. - XLSX results export. - Editable
Form export. - CSV results export. - PDF export. - JSON backup and
restore.

## 8. LEGACY / CLASSIC AND ADVANCED VERSIONS

Provide a version selector: - Legacy / Classic Version. - New / Advanced
Version.

Legacy: - Preserve original calculation logic and UI behavior from the
specified baseline. - Do not unintentionally modify existing
mathematical behavior.

Advanced: - Use the improved calculation engine. - Include exact equal
angular adjustment and self-checking.

Both versions must share compatible saved data.

Switching must never delete projects, history, inputs, or Form edits.

Always display the active version.

## 9. GLOBAL SELF-CHECK PANEL

Display PASS/FAIL/WARNING for: - Angular misclosure vs tolerance. -
Exact adjusted angular sum. - Linear misclosure and precision ratio. -
Sum of adjusted latitudes. - Sum of adjusted departures. - Coordinate
closure. - Area calculation. - Invalid input detection. - Rounding
consistency.

Allow configurable precision limits.

Explain failed checks in simple language and suggest corrections.

## 10. ADDITIONAL FEATURES --- IMPLEMENT ALL

-   Live recalculation while typing.
-   Undo/redo.
-   Multiple projects and traverses.
-   Duplicate, rename, and delete projects.
-   Bearing converter: WCB, QB, azimuth, DMS, decimal degrees.
-   Unit conversion.
-   Traverse sketch/plot preview using calculated coordinates.
-   Coordinate list table with copy-to-clipboard.
-   Keyboard shortcuts.
-   Mobile-responsive interface.
-   Searchable history.
-   Side-by-side calculation comparison.
-   Plain-language error messages.
-   Offline operation.

## 11. MANDATORY TEST DATA

Input angles:

`97°39'25"`, `112°06'40"`, `125°58'56"`, `105°40'06"`, `98°34'14"`.

Expected results: - Observed sum: `539°59'21"`. - Theoretical sum:
`540°00'00"`. - Misclosure: `+39"`. - Equal correction: `+7.8"` per
angle. - Whole-second corrections: `+8"`, `+8"`, `+8"`, `+8"`, `+7"`. -
Adjusted angles: 1. `97°39'33"` 2. `112°06'48"` 3. `125°59'04"` 4.
`105°40'14"` 5. `98°34'21"` - Adjusted sum: exactly `540°00'00"`.

Generate these results through the actual calculation engine. Never
hardcode them.

Test all calculation methods, edge cases, persistence, backup/restore,
imports, exports, version switching, and Legacy compatibility.

## 12. DEVELOPMENT AND CODE QUALITY

-   Inspect the repository before modifying anything.
-   Work systematically with a feature checklist.
-   Preserve baseline functionality.
-   Keep calculation logic separate from UI.
-   Use readable and maintainable C++.
-   Avoid unnecessary dependencies.
-   Do not implement placeholder buttons or fake functionality.
-   Test every implemented feature.
-   Verify data persistence and recovery.
-   Test Windows, Android, and Linux builds separately.
-   Do not claim a platform or feature works without verification.

## 13. DEVELOPMENT PHASES

1.  Inspect the specified Git commit and existing application.
2.  Establish the C++/Qt/CMake architecture.
3.  Implement and test the calculation engine.
4.  Build the complete UI and themes.
5.  Implement persistent JSON caching and history.
6.  Implement Form, PDF, XLSX, CSV, and JSON features.
7.  Implement Legacy/Advanced switching.
8.  Implement all additional features.
9.  Perform cross-platform builds and regression testing.
10. Verify every requirement against the original feature checklist.

## 14. FINAL DELIVERABLES

Provide: - Complete C++ source code. - CMake build configuration. -
Windows build. - Android APK and build configuration. - Linux build. -
All required assets and resources. - JSON-based persistent storage
implementation. - Automated test suite. - README and installation
instructions. - Build instructions for all platforms. - Implemented
feature checklist. - Test results and known limitations.

## FINAL NON-NEGOTIABLE INSTRUCTION

Build a real, complete, functional cross-platform surveying application,
not just a UI prototype.

Do not skip any requested feature. Do not remove existing functionality.
Do not use a database. Do not lose user data. Do not use hardcoded
calculation results.

**Priority: Mathematical accuracy → Feature preservation → Data safety →
Cross-platform compatibility → Simple UI/UX → Performance and
maintainability.**

Start by inspecting commit `7831ffc66b4dac911d7728f575d8671dcabd39c1`
and proceed systematically.
