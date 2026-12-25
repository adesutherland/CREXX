# Published provider dependency scan

CI-F15's fixture builds a `.rxplugin` module and a small shared-library root in different directories,
with identical copies of one loader-relative dependency. The original package
writer scans those source locations and reports conflicting dependency paths.
The repaired writer scans the already-copied package files. The control verifies
their manifest hashes and separately requires a missing module dependency to
fail. Scanning only ordinary dylib/so/dll suffixes incorrectly accepts that
missing `.rxplugin` dependency.

`provider_package_file_links` calls the public RXPA helper with both LINK_TARGETS
and concrete LINK_FILES, then checks copied linker-file hashes and the module's
discovered runtime dependency. This covers INTERFACE SDK packages whose concrete
import libraries have no owning TARGET_LINKER_FILE, such as PkgConfig::GTK3.

`provider_package_partial` reproduces a partial flat GTK-style closure: the
copied module/declared DLL and a transitive SDK DLL encounter identical library
bytes at different paths. Identical copies must pass and be staged once;
different bytes and a missing transitive DLL must fail.

Build the Rexx driver in an ordinary Debug tree first. The standalone project
uses that VM and driver to check its own native packages. It needs no inference
engine or model and installs nothing.

```sh
cmake --build cmake-build-debug --target qa-driver-check
cmake -S tests/rxpa/provider-package-copy -B /tmp/package-copy -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug -DCREXX_QA_BUILD="$PWD/cmake-build-debug"
cmake --build /tmp/package-copy
ctest --test-dir /tmp/package-copy --output-on-failure
```

Use the selected MSVC compiler on Windows. Sanitizer runs use `tools/asan-run.sh`;
the fixture libraries are scanned, not executed as a model/runtime test.

The manifest must list each published runtime dependency once. A declared file
and its discovered package copy have different source paths but the same
published identity. The control rejects duplicate metadata before a later
consumer can attempt to copy a dependency over its own hard link on Windows.
