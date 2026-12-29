# Build and package

Use Python 3.10 or newer, CMake 3.25 or newer and an x64 C++23 compiler. The
SKSE DLL needs Windows/MSVC and the pinned external SDK below. Offline core and
configuration tests can be built with `LP_BUILD_PLUGIN=OFF` without game SDKs.
All builds require the header-only `nlohmann_json` CMake package. Dependencies
remain external. The projection comes directly from the external CLAW source tree.
Pass `--offline` to prevent any resolver network access. The commands here
build files without installing mods or launching Skyrim.

Production sources and resources live in `development/earn-your-shape/src/main/`; test sources live in
`development/earn-your-shape/src/test/`. Generated files belong under ignored `target/` or an explicit
external build directory. A directory inside the source tree outside `target/`,
or a game/mod/overwrite/download destination, is refused by the Python tools.

## Branches

Start each independent change on `dev/<feature_name>` from `develop`.
At release time create `release_<version>` from the integration baseline,
merge the finished features into it and verify the resulting tree. Merge the
release into `main`, tag that commit, then synchronize `develop` with `main`.
A feature still under development stays on its own branch.

## Source companion

The separate source ZIP includes the expanded dependency sources under
`upstream/` and the exact CLAW inputs under `external/claw/`. The latter are
provided only in the source distribution for offline rebuilds. Use an x64
Visual Studio developer shell with CMake and Ninja on PATH. Provide the
official external RaceMenu header identified below. The dependency command
verifies the inventory, copies the expanded CommonLib SDK, supplies OpenVR
and builds the six CMake dependencies in an empty work directory. It writes
a candidate local configuration. Merge it into an existing `build.local.json`
or copy it when creating a fresh checkout.

```powershell
$env:CLAW_COMMON = (Resolve-Path -LiteralPath 'external/claw/development/common part').Path
python -B development/earn-your-shape/tools/build_dependencies.py --skee-header "<SKEE>/IPluginInterface.h"
Copy-Item -LiteralPath target/deps/build.local.json -Destination build.local.json -ErrorAction Stop
python -B development/earn-your-shape/tools/build.py all --source-sdk --offline --reproducible --jobs 1 --build-dir target/native
```

In a Git checkout use the neighboring `claw` repository at
[`claw/0.14.0`](https://github.com/Vhodnoylogin/claw/tree/c05ab71a8012faaf35764f5480bcaa89d22a4848)
or set `CLAW_COMMON` to the matching directory in another checkout.
The build tools never switch or edit other repositories. Skyrim, SKSE, SkyUI, the RaceMenu runtime,
mod manager profiles, Papyrus compiler, Spriggit, the compiler toolchain
and Emscripten are separate installations. No game directory is a build output.

## External inputs

- The CLAW-owned numerical evaluator uses interface `morph_matrix::v1`.
  The complete input directory must contain `include/Projection.h`,
  `src/Projection.inl` and `src/CMakeLists.txt`, with the LF bytes recorded in
  [projection-source.json](../src/main/dependencies/projection-source.json).
  The public interface is version 1. The shared
  [resolver](../src/main/python/projection.py) checks the header and CMake
  file before any build. For explicit paths use `--projection-dir`,
  `CLAW_COMMON`, or the local `projectionDir` setting in that order.
  With CMake use `-DCLAW_COMMON=<path to development/common part>`.
  The default is the sibling checkout. The resolver reads local files only.
  Native and WebAssembly compile the templates independently with strict
  floating-point settings. A local experiment may change the implementation.
  The native package and the editor lock require all three reviewed hashes.
  No CLAW runtime is required.

- CommonLibSSE-NG 9.1.0, revision
  `0c95630c29ff98f64caeea83c29ca373cf93e58b` in
  <https://github.com/Vhodnoylogin/CommonLibSSE-NG>. This is parent
  `a898f469851c464d05137bb74b069dd234897643` plus the authorized Papyrus
  object-array tag-mask correction. Archive SHA256:
  `ae915dc622a91b3ea126e3db58de7a4afcaee110d5b7b6dbccc20d42aa40101a`.
- Populate its OpenVR submodule at
  `60eb187801956ad277f1cae6680e3a410ee0873b` before building. An empty
  `extern/openvr` is insufficient for the universal SE/AE/VR target.
- Official RaceMenu `skee64/IPluginInterface.h`, SKSE64Plugins revision
  `9ebcb733e17be695f994cd2e9cc383043446bc02`. Required SHA256:
  `875410dd22230f76a014a6841004e7d346f5fa1c748cfff695f9f495234da277`.
  The header is a compile-time input; RaceMenu remains a separate runtime mod.
- An external CMake dependency prefix providing `spdlog`, `fmt`, `directxtk`,
  `directxmath`, `rapidcsv.h` and `nlohmann_json`. The local qualified prefix uses
  fmt 12.2.0 and spdlog 1.17.0, static Release libraries with dynamic MSVC CRT
  (`/MD`). Use one consistent dependency prefix and compiler.

CMake validates two SDK sentinel hashes and the official SKEE header hash. The
sentinels catch the known parent/revision mismatch; they are not a whole-tree
provenance audit. Obtain the declared SDK revision and preserve its source
identity separately.

The default CMake path builds CommonLib from source with every Skyrim runtime
enabled. CommonLib's tests, Xbyak, instruction patch safety fetch and automatic
prebuilt downloads are disabled. Earn Your Shape does not patch instructions.
An optional precompiled `CommonLibSSE.lib` can avoid rebuilding the SDK. The
qualified local artifact has SHA256
`7c66d088b907afaed5786ac11922dd5d721d452d1a66dac657a7bfa568368d5a`,
was built with MSVC 19.51.36256.0, `/MD`, SE/AE/VR enabled, Xbyak and patch safety
disabled. CMake requires MSVC 19.51 and verifies that artifact hash. It accepts
Release-like builds only; Debug requires a source SDK build. An independently
qualified rebuild can supply its recorded `LP_COMMONLIB_LIBRARY_SHA256`.

## Local setup and commands

Keep absolute machine paths in ignored root `build.local.json`:

```json
{
  "cmake": "<CMake installation>/bin/cmake.exe",
  "generator": "Visual Studio 18 2026",
  "projectionDir": "<verified CLAW projection root>",
  "commonlib": "<populated pinned CommonLib source>",
  "prefix": "<external dependency prefix>",
  "skeeHeader": "<official header directory>/IPluginInterface.h",
  "commonlibLibrary": "<optional qualified SDK build>/Release/CommonLibSSE.lib",
  "papyrusCompiler": "<optional Skyrim SE Papyrus compiler>/PapyrusCompiler.exe",
  "papyrusFlags": "<matching compiler flags>/TESV_Papyrus_Flags.flg"
}
```

Omit `commonlibLibrary` to compile SDK source. Omit `generator` to use CMake's
default. For Ninja, launch the x64 Visual Studio developer shell first and set
`generator` to `Ninja`; its compiler and linker environment must already exist.

Run from the repository root:

```text
python development/earn-your-shape/tools/build.py all
python development/earn-your-shape/tools/build.py configure --source-sdk
python development/earn-your-shape/tools/build.py build
python development/earn-your-shape/tools/build.py test
python development/earn-your-shape/tools/build.py papyrus
python development/earn-your-shape/tools/build.py package
```

`all` configures, builds and runs offline tests. If `papyrusCompiler` is supplied,
it also compiles the standalone Papyrus API using `papyrusFlags`; both inputs
must exist. It does not package. The
default build directory is `target/native`, configuration `Release`. Use
`--build-dir` to isolate another build; use a fresh build directory when changing
the generator, compiler, CRT or SDK mode. `--source-sdk` affects configuration.
The separate build and test commands use the already configured build tree.

For an offline, repeatable Release with MSVC 19.51 or newer, configure a fresh
directory using the same compiler, SDK and frozen dependency inputs:

```text
python development/earn-your-shape/tools/build.py all --reproducible --offline --projection-dir <verified-inputs> --build-dir <fresh-directory> --jobs 1
```

The equivalent CMake option is `LP_REPRODUCIBLE_RELEASE=ON`. It maps diagnostic
paths from the source and build directories and the configured dependencies to
stable names and enables deterministic compilation and linking for Release.
Keep SDK and projection path mappings before the source root. Otherwise
the offline kit embeds a different CommonLib diagnostic path for the same
header when the SDK lives inside the checkout under `target/deps`.
MSVC 19.51 produced different instructions in a standard library conversion
inside `Plugin.cpp` on repeated compiles with the same inputs. The reproducible
configuration uses `/cgthreads1` within each translation unit. The build can
still compile distinct files in parallel with `--jobs`.
Run reference builds serially and compare the resulting DLL and archives by
SHA-256. Packaging also requires identical compiled Papyrus and menu inputs.

The `papyrus` command does not require CMake. It invokes the configured compiler
with `LivingPhysique.psc`, `-f=<flags>`, `-i=<source directory>` and
`-o=<target/papyrus>` as separate arguments, from `development/earn-your-shape/src/main/papyrus`.
The MCM target also compiles `src/main/mcm/LivingPhysiqueMCM.psc` from its
own directory and deserializes the adjacent `LivingPhysiqueMCM/` project.
Both scripts retain their original names and the plugin keeps its original forms. The build creates
the output directory and verifies that the compiler produced a refreshed Skyrim
PEX. The compiler's account, host and timestamp fields are blanked in our
Skyrim 3.2 PEX metadata. This keeps the source basename, indexed strings,
line records and bytecode intact. The compiler can still emit different string
table orderings across invocations. Use one validated API PEX across all installer choices. No game script directory is used as output.
Actor-typed signatures require external Bethesda/SKSE script sources. Import
search order is this product's `development/earn-your-shape/src/main/papyrus`, then the directories listed
in optional `papyrusImports` (an array in build.local.json). Without that array,
the flags file's parent directory is used. Imported scripts are neither copied
into this repository nor emitted or redistributed by the packaging command.

To build only the independent simulation/configuration layer:

```text
python development/earn-your-shape/tools/build.py all --core-only --build-dir target/core
```

The direct CMake equivalents also require Python 3.10+ and use `-DLP_BUILD_PLUGIN=OFF` and
`-DCMAKE_PREFIX_PATH=<prefix>`. Plugin builds additionally supply
`LP_COMMONLIB_DIR`, `LP_SKEE_HEADER` and optionally `LP_COMMONLIB_LIBRARY`.
Targets are `LivingPhysique`, `earn-your-shape-core-tests` and
`earn-your-shape-config-tests`. CTest reports test failures and missing tests as
errors. These are source-level tests; compilation and CTest do not establish
SE, AE or VR game acceptance.

SDK, dependency prefix and compiler identities must still match the reviewed
external inputs. Compiler and linker upgrades require a new reference build.
Downloaded dependency source stays in generated output; no new source
redistribution licence is implied.

## Build the single game installer

Build the menu with the Papyrus compiler, flags, source imports, SkyUI public
headers and Spriggit 0.41 as described in [mcm.md](mcm.md). This lets players
choose whether they want to install the menu. After building the native plugin
in `target/native`, run the following.

```powershell
python -B development/earn-your-shape/tools/build.py mcm --build-dir target/native
python -B development/earn-your-shape/tools/package.py --build-dir target/native
$env:LP_INSTALLER_ZIP = (Resolve-Path 'target/package/EarnYourShape-0.4.0-SE.zip').Path
python -B development/earn-your-shape/src/test/python/run_suite.py --native target/native --component target/native/mcm
```

Set `LP_BRIDGE_SOURCE` to the MO2 API Bridge checkout's `development/src/main`
to test the XML with the real offline planner. The Python suite reports
missing historical fixtures separately.

| ZIP folder | Installed files |
| --- | --- |
| `00 Runtime` | DLL, BHUNP profile, optional-use BodySlide group filter, Papyrus API, user guide and license notices |
| `10 Modes` | Exactly one settings file selected from off, standalone and survival |
| `20 SkyUI` | Optional menu ESP and its PEX |
| `30 Training` | One set of HIMBO, CBBE and 3BA profiles, standard by default or regional |
| `fomod` | Installer schema and metadata |

Select one entry in each group. The three modes, two menu choices and two
training choices give twelve installation plans. The optional regional profiles
are generated from [reviewed choices](../tools/regional/preview.py). Use the
[offline checks](../src/test/regional/README.md) for parity with the editor.

The packager rejects incomplete builds, mismatched projection receipts and
changed dependency notices. It reopens the ZIP and compares all payload hashes.
Its adjacent manifest records input and payload hashes. See the
[0.3.1 checks](../src/test/release/0.3.1.md) for game results.

For the [editor](../../morphbench-plugin/src/main/docs/build.md), use Emscripten
6.0.13, its runtime notices and the same dependency prefix. In the source
companion set `jsonInclude` to the absolute path to `target/deps/prefix/include`
and retain `CLAW_COMMON` from the native build. Run `python -B build.py --offline`
in `development/morphbench-plugin`. Keep the release lock unchanged.

To regenerate the corresponding source ZIP, run the following from the
committed release checkout. Supply the verified `upstream` directory of
this release and the same CLAW checkout. The source tool includes all
product files under `development`, records the Git revision and file digests
in `SOURCE.json` and rejects nested archives and game binaries.

```powershell
python -B development/earn-your-shape/tools/source_companion.py --upstream '<extracted-kit>/upstream' --output target/package/EarnYourShape-0.4.0-source.zip
```

## Comparing repeated Papyrus builds

Copy each pair of the authored PEX files into its own temporary directory.
Run `PapyrusAssembler.exe LivingPhysique -D` and
`PapyrusAssembler.exe LivingPhysiqueMCM -D` in each directory. Compare the
resulting listings from the product root with

```text
python -B development/earn-your-shape/src/test/python/compare_pex_listings.py <tested-listings> <rebuilt-listings>
```

The helper compares these specific scripts after sorting declaration blocks
and renaming jump labels consistently. It preserves operation order and
branch destinations. It is useful when matching source and toolchain produce
different PEX table orderings. A successful comparison is separate from
running the exact PEX files in the game.
