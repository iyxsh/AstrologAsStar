# AstrologAsStar

Astrolog32 Refactoring Project - A Natal Chart Calculation Engine Based on Swiss Ephemeris

## Project Overview

AstrologAsStar is a refactoring of the classic Astrolog32 (baseline: Astrolog32 v3.51): it preserves the original's core calculation capability, rewrites it in modern C++, and integrates the Swiss Ephemeris library for high-precision celestial positions.

It has completed **all of the P0–P3 alignment** per [`docs/REFACTOR-ALIGN-PLAN.md`](docs/REFACTOR-ALIGN-PLAN.md) — the natal chart & config layer, dynamic charts, relationship charts, the time-lord family, and tables, plus the city Atlas and historical time zones; validated throughout by a triad of "original-engine golden diff + independent ephemeris cross-check + self-authored oracle unit tests".

## Project Structure

```
AstrologAsStar/
├── astroproject/                 # Engine and library
│   ├── include/
│   │   ├── astrolog.h            # Main engine header
│   │   ├── astrolog_lib.h        # Library interface (ChartInput + Get*MachineText / Get*JSON)
│   │   ├── core/                 # 30 computation module headers (see "Core Features")
│   │   ├── data/signs.h          # Zodiac sign data
│   │   ├── models/               # Data models (chart_data / settings / arabic_parts / version)
│   │   └── utils/                # Utilities (TransU / formatter / parser / utils)
│   ├── src/
│   │   ├── astrolog.cpp          # Engine core (@0203 machine-row single-source writer + Get* APIs)
│   │   ├── core/                 # 30 computation module implementations (same-named .cpp)
│   │   └── utils/                # Utility implementations
│   ├── cli/main.cpp              # CLI entry point: astrolog32-cli
│   ├── data/                     # Data assets
│   │   ├── ephe/                 #   Swiss Ephemeris data (DE431 .se1, etc.)
│   │   ├── tz/                   #   Bundled IANA historical time-zone database
│   │   ├── atlas/                #   City Atlas (26,707 cities)
│   │   └── houselord_prose.json  #   House-lord 144-entry Chinese prose (data asset)
│   ├── swe/                      # Swiss Ephemeris (source + sidereal-time helper)
│   ├── vendor/date/              # Vendored third-party library (Howard Hinnant date)
│   ├── test/unit/                # ctest unit / diff cases (30 unit_*.cpp)
│   └── CMakeLists.txt
├── test/                         # Golden samples and diff net (repo level)
│   ├── golden/                   #   Original-engine goldens (@0203, etc.)
│   ├── verify_cli.py             #   Relative contract: 383 golden diffs
│   ├── verify_abs.py             #   Absolute precision vs. industry benchmark
│   ├── verify_{progress,arabic,grands}.py   # Independent ephemeris / per-feature cross-checks
│   └── gen_*_goldens.py          #   Golden generators
├── docker/                       # CI builder image Dockerfiles (8 platforms + cnb variants)
├── scripts/                      # Build / CI helper scripts (gen-gitlab-ci.py, etc.)
├── docs/                         # Alignment plan and accuracy-baseline docs
├── README.md · README.en.md
└── LICENSE · NOTICE
```

## Core Features

### Natal Chart & Base Calculation
- Ten planets + lunar nodes (true / mean) + Lilith + five asteroids (Chiron / Vesta / Pallas / Juno / Ceres)
- Fixed-star position calculations (star catalog enabled)
- Multiple house systems (Placidus, Koch, Regiomontanus, Campanus, etc.; the house-system matrix is frozen as CI goldens)
- Arabic parts (177-entry table)
- High-precision ephemeris: Swiss Ephemeris DE431 bundled; the default tier reaches the ~0.001″ industry benchmark

### Aspects & Patterns
- All planetary aspects + orb calculations
- Aspect masking configuration (filter by object / aspect)
- Chart-pattern recognition API
- Reception (including the exaltation table)

### Dynamic Charts (P2)
- Secondary progressions — `--progto`
- Transit charts — `--transit`
- Solar / lunar arc — `--solararc`
- Solar / lunar return — `--solarto` / `--lunarto`
- Navamsa chart (D9) — `--navamsa`
- Harmonic chart — `--harmonic N`

### Relationship Charts (P2/A10)
- Synastry (relationship grid) — `--synastry`
- Composite chart — `--composite`
- Midpoint (time-space midpoint) — `--midpoint`
- Antiscia / contra-antiscia / dodekatemoria — `--antiscia`

### Time-Lord Family (P3)
- Planetary hours — `--phours`
- Profection — `--profto`
- Decennials — `--decennial`
- Firdaria — `--firdaria`
- Zodiacal Releasing — `--zodrel`
- Biorhythm — `--biorhythm`

### Tables
- Solar / lunar eclipse tables — `--eclipse`
- Gregorian month / year calendar — `--calendar` / `--calendar-year`
- Ephemeris table — `--ephemeris`
- House lords — `--houselord`

### Data Output & Tools
- Text chart output
- Machine-readable rows (`@XXXX`, 9 decimals; the golden-diff anchor)
- JSON output — `--json`
- City Atlas (26,707 cities) — `--city` / `--autocity`
- Historical time zones (IANA tzdata) — `--geozone` / `--autozone`

## Compilation Instructions

### System Requirements

- C++ compiler (MSVC, GCC, Clang)
- CMake 3.10+
- Windows or Linux operating system

### Basic Compilation Steps

```bash
# Create build directory
mkdir build
cd build

# Configure project
cmake ..

# Build
cmake --build .
```

### Compilation on Windows

The project is pre-configured with a Visual Studio solution; you can open and compile it directly in Visual Studio, or generate the solution using CMake:

```bash
cmake -G "Visual Studio 17 2022" -A Win32 ..
```

### Debug and Release Modes

#### Debug Mode (Default)
```bash
cmake -DCMAKE_BUILD_TYPE=Debug ..
```

#### Release Mode
```bash
cmake -DCMAKE_BUILD_TYPE=Release ..
```

### Output Files

After compilation, executable files and libraries are located at:

- **Debug Mode**: `astroproject/bin/windows/Debug/`
- **Release Mode**: `astroproject/bin/windows/Release/`
- **Library Files**: `astroproject/lib/windows/Debug/` or `Release/`

## Library Interface

The project provides library interfaces for use as either a dynamic or static library:

### Static Library
- `astrolog32.lib` - Static linking library

### Dynamic Library
- `swedll32.dll` - Swiss Ephemeris runtime DLL

### API Example

Every capability is exposed as a pair of `ChartInput` (natal chart / target date) + `Get*MachineText` (`@XXXX` machine rows) / `Get*JSON`.

> ★ Sign convention (universal across modules, must be respected): `zon` and `lon` are **both west-positive** — UTC+8 is passed as `-8`, and east longitudes as negative values (Beijing `-116.4`); `UT = local + zon`.

```cpp
#include "astrolog_lib.h"

// (1) Build natal-chart input (fields: yea / mon / day / tim / dst / zon / lon / lat)
ChartInput ci{};
ci.yea = 1958; ci.mon = 7; ci.day = 4;
ci.tim = 12.01;   // Local clock time (hours)
ci.dst = 0;       // Daylight offset
ci.zon = -8.0;    // Time zone (west-positive: UTC+8 = -8)
ci.lon = -116.38; // Longitude (west-positive: east = negative)
ci.lat = 39.9;    // Latitude (north-positive)

// (2) Natal chart: machine rows (@0203, 9 decimals, for golden diff) / JSON
std::wstring machine = GetChartMachineText(ci);
std::string  json    = GetChartJSON(ci);

// (3) Dynamic / relationship / time-lord (examples; all come as ...MachineText / ...JSON pairs)
std::wstring prog = GetProgressedMachineText(ci, 1, 15, 2030, "12:00", 0, -8.0); // Progressions
std::wstring sr   = GetSolarReturnMachineText(ci, 2026);                          // Solar return
std::wstring comp = GetCompositeMachineText(ci, ciOther);                         // Composite (two charts)
std::wstring dec  = GetDecennialMachineText(ci, /*planetOrder=*/0, /*startWith=*/0); // Decennials

// (4) Tables
std::wstring ecl  = GetSolarEclipseTableText(ci);                                 // Solar eclipses @0503
```

For the remaining interfaces (`GetTransitMachineText` / `GetSolarArcMachineText` /
`GetLunarReturnMachineText` / `GetMidpointMachineText` / `GetSynastryGridMachineText` /
`GetAntisciaMachineText` / `GetPlanetaryHoursMachineText` / `GetProfectionMachineText` /
`GetFirdariaMachineText` / `GetZodRelMachineText` / `GetBiorhythmMachineText` /
`GetCalendarMonthText` / `GetEphemerisText` / `GetHouseLordMachineText` /
`GetReceptionMachineText` / `GetNavamsa*` / `GetHarmonic*`, etc.), see the per-declaration
comments in [`astroproject/include/astrolog_lib.h`](astroproject/include/astrolog_lib.h).

## Command-Line Tool

`astroproject/cli/main.cpp` provides `astrolog32-cli`. Natal input uses `-qb ...`; output format is chosen with `--json` / `--text`. Key switches:

| Category | Switches |
|----------|----------|
| Natal / output | `--aspects` `--grands` `--json` `--text` `--o0` `--output` `--cfg` |
| Dynamic | `--progto M D Y T` `--transit M D Y T` `--solararc M D Y T [1\|2\|4]` `--solarto Y` `--lunarto Y M` `--navamsa` `--harmonic N` |
| Relationship | `--synastry` `--composite` `--midpoint` `--antiscia` |
| Time-lord | `--phours` `--profto` `--decennial [--decennial-zodiacal --decennial-startwith N]` `--firdaria [--firdaria-bonatti]` `--zodrel [--zodrel-sign N --zodrel-period N --zodrel-egyptian --zodrel-27cap]` `--biorhythm` |
| Tables | `--eclipse [lunar]` `--calendar` `--calendar-year` `--ephemeris` `--houselord` |
| Geo / time zone | `--city NAME` `--autocity` `--autocity2` `--geozone` `--autozone` |

## Planets and Celestial Bodies

The project supports calculations for the following celestial bodies:

| Body | Description |
|------|-------------|
| Sun | Sun |
| Moon | Moon |
| Mercury | Mercury |
| Venus | Venus |
| Mars | Mars |
| Jupiter | Jupiter |
| Saturn | Saturn |
| Uranus | Uranus |
| Neptune | Neptune |
| Pluto | Pluto |
| Chiron | Chiron |
| Vesta | Vesta |
| Pallas | Pallas |
| Juno | Juno |
| Ceres | Ceres |
| Lunar Nodes | North Node, South Node |

## Dependencies

- **Swiss Ephemeris**: Provides high-precision ephemeris calculations
- **C++ Standard Library**: Standard Template Library and string handling

## License

This project is licensed under the original Astrolog32 license. See the LICENSE file for details.

## Contributions

Issues and pull requests are welcome.

## References

- [Swiss Ephemeris](https://www.astro.com/swisseph/)
- [Astrolog](https://www.astrolog.org/)
- Alignment plan & acceptance archive: [`docs/REFACTOR-ALIGN-PLAN.md`](docs/REFACTOR-ALIGN-PLAN.md) · Accuracy baseline: [`docs/ACCURACY-BASELINE.md`](docs/ACCURACY-BASELINE.md)
