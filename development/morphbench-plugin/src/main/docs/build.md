# Rebuild the workbench

Run the commands here from the editor directory at development/morphbench-plugin.
The build uses the enclosing Earn Your Shape checkout. The [source lock](../resources/native-source.json)
covers the [shared module list](../../../../earn-your-shape/src/main/model-sources.txt),
its files, the [workbench inputs](../../../../earn-your-shape/src/main/workbench/workbench-sources.txt), settings, profiles, the projection and the external JSON headers. The revision
in this lock identifies the reviewed native baseline. Unrelated commits leave the
input lock unchanged. The external build report identifies the packaging revision.

One ZIP offers standard and regional mappings. The build derives the latter
from the [game profile selection](../../../../earn-your-shape/tools/regional/preview.py).
The lock covers the generator and profile inputs. The generated source.json
records the SHA-256 of each alternative under regionalProfiles. Use
[check_packages.py](../../../../earn-your-shape/src/test/regional/check_packages.py)
to compare the editor with the installed variant in a game ZIP.

Use Python 3.12+ and an external Emscripten SDK with C++23/libc++ support and the exact
nlohmann/json headers used by the native build. Generated output stays in `target/`
or in an explicit external build directory.

Use Git on PATH for build metadata. The source archive itself works without
a Git checkout. Use the SDK environment from Emscripten 6.0.13 for release
parity. Create ignored `build.local.json` with absolute paths. The example
shows the runtime licenses used by the 0.3.0 build.

```json
{
  "emscripten": "<emsdk>/upstream/emscripten/em++.py",
  "jsonInclude": "<native-prefix>/include",
  "runtimeNotices": {
    "Emscripten": "<emsdk>/upstream/emscripten/LICENSE",
    "musl libc": "<emsdk>/upstream/emscripten/system/lib/libc/musl/COPYRIGHT",
    "LLVM libc++": "<emsdk>/upstream/emscripten/system/lib/libcxx/LICENSE.TXT",
    "LLVM libc++abi": "<emsdk>/upstream/emscripten/system/lib/libcxxabi/LICENSE.TXT",
    "LLVM libunwind": "<emsdk>/upstream/emscripten/system/lib/libunwind/LICENSE.TXT",
    "LLVM compiler-rt": "<emsdk>/upstream/emscripten/system/lib/compiler-rt/LICENSE.TXT"
  },
  "projectionDir": "<claw-checkout>/development/common part"
}
```

For a normal build use python build.py. Supply --config followed by an absolute JSON
path to keep configuration outside the checkout. Old nativeSource settings may only
refer to the directory containing this product. Remove obsolete overrides.

When native inputs change, first review and commit them. Then refresh the lock
explicitly in a separate commit.

```powershell
python build.py --pin-source --pin-only
python build.py
```

Native and WebAssembly builds use the same CLAW projection v1 snapshot.
The [native build guide](../../../../earn-your-shape/docs/build.md) describes its origin
and required files. Use `python build.py --offline --projection-dir <directory>`
or set `projectionDir` as shown above. Supply the directory containing
`include/Projection.h`, `src/Projection.inl` and `src/CMakeLists.txt`.
Lock schema 3 binds their bytes and the native resolver. The matching
[CLAW 0.14.0 revision](https://github.com/Vhodnoylogin/claw/tree/c05ab71a8012faaf35764f5480bcaa89d22a4848/development/common%20part)
contains the three inputs. They are compiled from this external checkout.
A changed interface, implementation or CMake definition fails validation.

Ordinary builds reject a missing or changed dependency lock. A recorded Git revision
identifies its origin; the complete pinned file hashes are authoritative when other
files in the native repository advance. The builder verifies every shared input
and JSON header before compilation, rejects changes to either or to authored UI
assets during compilation, and records the compiler command/version, JSON headers,
runtime asset hashes and final archive identity in `target/build-report.json`.
The compiler maps the Earn Your Shape source, JSON include and Projection roots
to stable diagnostic names. With the same toolchain and inputs, moving these
trees to a different directory preserves the generated WebAssembly and ZIP.

Emscripten produces one local classic `kernel.js` script containing the compiled
WASM bytes. `SINGLE_FILE`, synchronous compilation and `DYNAMIC_EXECUTION=0` avoid
fetching a `.wasm` file or requiring JavaScript evaluation permission. The module
factory is `LivingPhysiqueModule`; its C ABI exports only the JSON workbench entry,
response size and allocation functions. Exceptions are caught by the C++ protocol
boundary. Memory starts at 16 MiB and is capped at 64 MiB.

Native actor selectors and scheduling settings remain in the configuration when
the matrix editor validates, replays and exports `settings.json`. They configure
the SKSE adapter. The browser advances game time through list pauses and omits
the native worker, actor registry and deferred application queue from WebAssembly.

The package contains runtime HTML/CSS/JS/JSON only. It excludes source bundles,
compilers, game assets and test inputs. `notices.json` retains exact dependency
licence texts, including the MIT notices for Earn Your Shape and CLAW. A successful build is not
native/WASM arithmetic equivalence or a browser/game qualification result; run the
separate offline verification and actual Morphbench preview checks.
