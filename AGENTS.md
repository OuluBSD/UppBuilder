# AGENTS - UppBuilder Guide

> **Start here:** the map of all public OuluBSD and OuluLinux repositories and the shared agent rules are in [OuluBSD/Map](https://github.com/OuluBSD/Map). Read its [AGENTS.md](https://github.com/OuluBSD/Map/blob/main/AGENTS.md) first; this file adds the rules for this repository.

**Target Audience**: AI agents and developers building, maintaining, or extending `UppBuilder`.

---

## 🏛️ Role in the Ecosystem

`UppBuilder` is the **Tier 2 smart meta-builder and `umk` orchestrator** in the OuluBSD U++ modularization hierarchy:

```
UppBootstrap  -->  UppBuilder  -->  BazaarCore  -->  Downstream Repos
(Stage 1 umk)     (3-Pillar)        (Foundation)      (SkylarkManager, SuperIntelligence, DevEnv...)
```

1. **`UppBootstrap`**: Bootstraps the primitive `umk` compiler from pristine C++ source.
2. **`UppBuilder` (this repo)**: Orchestrates builds, evaluates `.upp` manifests with conditional flags, runs the **3-Pillar Bridge** (Redirects, Overlays, Patches), materializes `staged/uppsrc`, generates dependency/coupling graphs, and manages deterministic output binaries.
3. **`BazaarCore`**: Supplies the modular foundation assembly (`staged/uppsrc` + `uppsrc/Core/Ext` + Tier 3 packages).
4. **Downstream Repos**: Consumes `UppBuilder` for single-command builds with automatic multi-assembly resolution.

---

## 🔒 Essential Invariants

1. **Zero External Runtime Dependencies**:
   - `UppBuilder` must compile with standard C++17 compilers (`clang++`, `g++`, `cl.exe`) without requiring Python, Perl, Node, or external libraries.
   - Bootstrappable standalone via `./bootstrap.sh` (POSIX) or `bootstrap.bat` (Windows).
2. **Strict Exit Codes**:
   - Return `0` strictly when build or analysis succeeds.
   - Return non-zero (`1`) on any compiler failure, link failure, circular dependency failure, or missing package. Never swallow errors.
3. **Deterministic Shared-Cache Output Paths**:
   - Technical binaries are placed into a single machine-wide artifact tree: `<output_cache>/<CONFIG_KEY>/<target>` (e.g., `~/.cache/upp.out/CLANG.Blitz.Debug.Debug_Full.Shared/ManagerSkylark`). The cache root comes from the selected target profile's `OUTPUT_CACHE` (`~/.cache/upp.out` on POSIX, `%LOCALAPPDATA%/u++/out` on Windows by default) and is passed to umk as `--out-dir`, so every repository shares one tree: an identical package+config combination is compiled once machine-wide, the way upstream umk/TheIDE behaves.
   - `CONFIG_KEY` follows umk's dot convention `<METHOD>.<Sorted.InitCaps.Flags>` (e.g., `CLANG.Blitz.Debug.Debug_Full.Shared.Tui`); platform and builder tokens are intentionally absent because the cache is host-local and the method name already encodes the builder.
   - Repo-local `bin/<CONFIG_KEY>/<target>` plus user-friendly entrypoints (`bin/<target>` and `bin/<subpath>/<target>`) are created as relative symlinks into the cache on POSIX, or copied on Windows when unprivileged.
   - Caveat: two checkouts/worktrees building the same target name with the same config share one technical file (last build wins until a source change forces a relink) — the same semantics upstream umk had with its single output directory.
4. **Non-Destructive Upstream**:
   - Upstream `ultimatepp/uppsrc` is never modified directly. Changes are projected via staging overlays or materialized into `BazaarCore/staged/uppsrc`.

---

## 🧩 Component & Class Map

| Component | Files | Description & Responsibilities |
|-----------|-------|--------------------------------|
| **CLI & Dispatch** | [`main.cpp`](main.cpp) | Argument parsing, sibling repo auto-discovery, assembly root ordering, exit code orchestration. |
| **Manifest Parser** | [`UppParser.h`](UppParser.h), [`UppParser.cpp`](UppParser.cpp) | Parses `.upp` packages, extracts flags, files, mainconfigs, and evaluates conditional `uses(FLAG)`. |
| **3-Pillar Bridge** | [`Bridge.h`](Bridge.h), [`Bridge.cpp`](Bridge.cpp) | Implements Package Redirection (`redirects.json`), File Overlays (`overlays.json`), and Surgical Patches (`patches/`). Materializes `staged/uppsrc` and staging workspaces. |
| **Dependency Graph**| [`DepGraph.h`](DepGraph.h), [`DepGraph.cpp`](DepGraph.cpp) | Builds active package dependency DAGs, detects cycles, topological sorts, and exports to Mermaid, Graphviz DOT, or JSON. |
| **Header Coupling** | [`HeaderScanner.h`](HeaderScanner.h), [`HeaderScanner.cpp`](HeaderScanner.cpp) | Scans `#include` directives across assemblies, maps headers to packages, identifies undeclared dependencies, and generates coupling markdown reports. |
| **Flag Auditor** | [`FlagAuditor.h`](file:///home/sblo/OuluBSD/UppBuilder/FlagAuditor.h), [`FlagAuditor.cpp`](file:///home/sblo/OuluBSD/UppBuilder/FlagAuditor.cpp) | Portage-style package flag auditor: scans code flags (`flagFLAG`), compares against `.upp` `acceptflags`, identifies unaccepted code flags, and generates patches. |
| **USE Model** | [`UseModel.h`](file:///home/sblo/OuluBSD/UppBuilder/UseModel.h), [`UseModel.cpp`](file:///home/sblo/OuluBSD/UppBuilder/UseModel.cpp) | Semantic USE flags, scopes (`global`, `accepted`, `main_only`), transitions, conflict detection, and compilation flag projection. |
| **Policy Engine** | [`PolicyEngine.h`](file:///home/sblo/OuluBSD/UppBuilder/PolicyEngine.h), [`PolicyEngine.cpp`](file:///home/sblo/OuluBSD/UppBuilder/PolicyEngine.cpp) | Portage-style `.uppbuilder/` hierarchy parser (`make.conf`, `package.use`, `package.mask`, `package.force`). |
| **EscBuild Parser** | [`EscBuildParser.h`](file:///home/sblo/OuluBSD/UppBuilder/EscBuildParser.h), [`EscBuildParser.cpp`](file:///home/sblo/OuluBSD/UppBuilder/EscBuildParser.cpp) | U++ Esc-syntax parser extracting `.escbuild` metadata, functions (`src_unpack`, `src_compile`, `src_install`), providers, and dependencies. |
| **Profile Manager** | [`ProfileManager.h`](file:///home/sblo/OuluBSD/UppBuilder/ProfileManager.h), [`ProfileManager.cpp`](file:///home/sblo/OuluBSD/UppBuilder/ProfileManager.cpp) | Target profile resolution (`NativeClang`, `NativeGcc`, `MsvcX64`, `WasmBrowser`), profile inheritance, and shared global build cache resolution (`OUTPUT_CACHE` in make.conf; default `~/.cache/upp.out`, `%LOCALAPPDATA%/u++/out`) used as the technical output root and passed to umk as `--out-dir`. |
| **Provider Planner** | [`ProviderPlanner.h`](file:///home/sblo/OuluBSD/UppBuilder/ProviderPlanner.h), [`ProviderPlanner.cpp`](file:///home/sblo/OuluBSD/UppBuilder/ProviderPlanner.cpp) | Cross-platform capability resolver for `Virtual/*` dependencies (`vcpkg`, `apt-get`, `brew`, `plugin/*`). |
| **Overlay Manager** | [`OverlayManager.h`](file:///home/sblo/OuluBSD/UppBuilder/OverlayManager.h), [`OverlayManager.cpp`](file:///home/sblo/OuluBSD/UppBuilder/OverlayManager.cpp) | Portage-style overlay discovery, package traversal across CapitalCase categories, package search, and git overlay synchronization. |
| **Umk Driver** | [`UmkDriver.h`](UmkDriver.h), [`UmkDriver.cpp`](UmkDriver.cpp) | Discovers `umk`, scans `~/.config/u++/theide/*.bm` build methods, generates canonical config keys (umk dot convention `<METHOD>.<Flags>`), passes the shared cache root as `--out-dir`, and executes compilation jobs. |
| **Runtime Harvester**| [`RuntimeDeps.h`](RuntimeDeps.h), [`RuntimeDeps.cpp`](RuntimeDeps.cpp) | Recursively scans ELF `DT_NEEDED`, PE import tables, or Mach-O `LC_LOAD_DYLIB` to bundle dynamic dependencies with `--copy-deps`. |
| **Shared Utilities**| [`UppBuilder.h`](UppBuilder.h), [`UppBuilder.cpp`](UppBuilder.cpp) | Cross-platform filesystem helpers, string processing, child process spawning, and entrypoint creation. |

---

## 🔍 Multi-Assembly Resolution Order

When building a package from any workspace, `UppBuilder` auto-resolves sibling repositories in the following order:

1. **`BazaarCore/staged/uppsrc`**: Patched upstream Core and foundation assemblies.
2. **`BazaarCore/uppsrc`**: Modular packages (`Core/Ext`, `Docking`, `Terminal`, `Manager`, `VirtualGui`...).
3. **`SuperIntelligence/uppsrc`** (or `SuperIntelligence`): AI/LLM agent packages (`SweAgent`, etc.).
4. **`CommandCenter/uppsrc`** (or `CommandCenter`): DropTerm and terminal multiplexing.
5. **Target Repository**: Local roots (`uppsrc`, `upptst`, `src`, `.`).
6. **Command-Line Overrides**: `--add-root <dir>` / `-a <dir>`.

**Explicit-root rule (UppBuilder/1/1):** CLI worktree roots (`--uppsrc-dir`, `--bazaarcore`, `--superintelligence`, `--vfs`) are searched before the list above. A root supplies only the packages it actually contains; unresolved packages fall through to the next root, and the staged foundation stays as fallback when `--uppsrc-dir` is given. Bare names match only a package directly under a root (`Core` never resolves to `Vfs/Core/Core.upp`). `--flag=value` and `--flag value` are equivalent. Global config defaults are unchanged.

Acceptance check (zero `NOT FOUND`), from `SuperIntelligence-merge`. Set the three roots first (the values below are placeholders; use your checkout paths):
```bash
export SI=/path/to/SuperIntelligence-merge   # SI worktree root (uses uppsrc/)
export BC=/path/to/BazaarCore                # BazaarCore worktree root
export VFS=/path/to/VFS                      # VFS worktree root
for p in SuperIntelligence/Ctrl Core/SSL Ctrl/Lib Vfs/Core; do
  uppbuilder --uppsrc-dir=$SI/uppsrc --bazaarcore=$BC --vfs=$VFS --dump-deps $p | grep -c 'NOT FOUND'
done   # each must print 0
```
Circular-dependency notices are a repository-content issue (currently `Core/Ext <-> Core`, and `Draw <-> plugin/png`), not a lookup failure.

`--uppsrc-dir <path>` overrides the first assembly root (and staged-root discovery) without changing the `--upstream` source used for patch materialization.

---

## 🛠️ Common Recipes & Commands

### 1. Building Packages
```bash
# Debug build (default method)
uppbuilder TargetPackage

# Explicit compiler method and release mode
uppbuilder TargetPackage -m CLANG -r

# Multi-threaded build with specific job count
uppbuilder TargetPackage -m GCC -H 8 -v

# Link shared libraries
uppbuilder TargetPackage -s
```

### 2. Dependency & Coupling Inspection
```bash
# Print resolved dependency list in topological build order:
uppbuilder --dump-deps TargetPackage

# Generate Mermaid architecture diagram:
uppbuilder --graph mermaid TargetPackage

# Scan header coupling and export markdown report:
uppbuilder --scan-headers Core --report-headers core-coupling-report.md
```

### 3. Portage USE Management & Auditing
```bash
# Explain a semantic USE flag:
uppbuilder explain-use sqlite
uppbuilder explain-use virtualgui

# Inspect effective USE model and U++ flag projections for a package:
uppbuilder use TargetPackage --use "+sqlite -gtk st"

# Audit package acceptflags against code usages:
uppbuilder --audit-flags TargetPackage
uppbuilder --audit-flags --audit-patch

# Build package applying USE flags:
uppbuilder TargetPackage --use "+sqlite +virtualgui"
```

### 4. Assembly Patching & Materialization
```bash
# Materialize staged/uppsrc from pristine upstream ultimatepp + patches:
uppbuilder --apply-patches --upstream ~/upp/uppsrc --staged-dir ../BazaarCore/staged/uppsrc -v

# Reverse-diff modified packages into surgical patch files:
uppbuilder --make-patches --upstream ~/upp/uppsrc --staged-dir ../BazaarCore/staged/uppsrc
```

### 5. Target Profiles & UppOverlay Catalog
```bash
# List all target profiles:
uppbuilder profile list

# Show detailed profile configuration:
uppbuilder profile show NativeClang

# List all virtual capability providers:
uppbuilder virtual list

# Resolve a virtual capability to host package manager command:
uppbuilder virtual resolve Virtual/Sqlite

# List all packages indexed in UppOverlay:
uppbuilder overlay list

# Inspect an overlay package from its .escbuild specification:
uppbuilder overlay info DevCpp/BazaarCore
uppbuilder overlay info DevUtil/UppBuilder

# Build with a specific target profile (overriding method, USE flags, and cache):
uppbuilder TargetPackage --profile NativeClang
```

---

## 🪟 Windows (MSVC) Notes — verified 2026-12-20 on the HX90 build machine

1. **Native build driver**: `uppbuilder.exe` builds and runs natively on Windows
   (repo root; MSVC method key `MSVS22x64`). Proof output:
   `BazaarCore\bin\MSVS22x64-Blitz-Debug-Debug_Full-Msc-Shared-Win32\Manager.exe`
   (exe + .pdb + .ilk).
2. **MSVC environment**: run builds from a `vcvars64`-initialized prompt (VS 18;
   `vswhere.exe` under `C:\Program Files (x86)\Microsoft Visual Studio\Installer\`
   probes the installation).
3. **Runtime DLLs**: built executables need `C:\Users\sblo\vcpkg\installed\x64-windows\bin`
   on PATH to launch (vcpkg provider tree).
4. **umk fallback proven**: `C:\Users\sblo\upp\umk.exe` built DeepCfrTrainer
   debug+release standalone (output dirs `MSVS22x64-Blitz-Console-Debug-Debug_Full-*-Win32`,
   `MSVS22x64-Blitz-Gui-Msc-Release-Shared-Win32`).
5. **Debug vs release**: debug is ~12x slower on real workloads (DeepCfrTrainer A/B:
   13541 s vs 1099 s per iteration, identical trajectories to the same seed).
   Use release for results; debug only to check for crashes; reproduce a release
   crash, then rerun under debug + debugger for call stacks.
6. **PDB discipline**: `.pdb` lands in the method output dir — copy it next to any
   copied `.exe`, else debugger/probe stacks resolve to addresses only.
7. **SMB-share sources** (repos on `Z:`): configure git before any commit flow:
   `git config --global --add safe.directory Z:/home/sblo/<repo>` and
   `git config --global core.longpaths true` (dubious-ownership and >260-char
   filename failures are otherwise guaranteed; dangling symlink dirs produce
   `git add` warnings but do not block commits).
8. **Power management**: Windows Update auto-reboot disabled
   (`NoAutoRebootWithLoggedOnUsers=1`) and all idle-sleep/hibernate timeouts set
   to 0 — unattended builds are safe from power management, not from manual
   reboots (relaunch commands live in the project handoffs).
9. **VS toolset updates break .bm pins**: Visual Studio self-updates remove old
   MSVC toolset dirs; a `.bm` with absolute `PATH`/`INCLUDE`/`LIB` (e.g.
   `MSVS26x64.bm` pinning `14.51.36231`) then fails instantly and silently
   (cl.exe "not found", empty build errors — 0.4 s failure with no compiler
   output). After any VS update, bump the toolset version in the `.bm` files
   (verified fix: 14.51.36231 → 14.52.37025 on 20.12.2026) or switch the `.bm`
   to vcvars-discovered paths. Also note `Get-Process DeepCfrTrainer` will not
   match a process named `DeepCfrTrainer-release` — wildcard the name.

---

### 6. Windows-equivalent builds under Wine + MSYS2

`scripts/wine-build.sh` runs the Windows `uppbuilder.exe` under Wine with the MSYS2
clang64 toolchain. It uses a persistent work directory by default (`~/.cache/wine-uppbuild`)
and the shared MSYS2 location by default (`/yhteinen/active/msys64`). Override either with
`WB` or `MSYS_ROOT` when the paths differ:

```bash
WB="$HOME/.cache/wine-uppbuild" \
MSYS_ROOT=/yhteinen/active/msys64 \
  scripts/wine-build.sh "$HOME/OuluBSD/SoftScript" tests/PythonVM
```

The work directory must already contain `bin/umk.exe`, `bin/uppbuilder.exe`, and
`bin/CLANGMSYS.bm`; `deps/include` and `deps/lib` hold extra headers and libraries such
as xxHash. Install the same build method in Wine's `%APPDATA%\\u++\\theide` directory.
See [`scripts/CLANGMSYS.bm.example`](scripts/CLANGMSYS.bm.example) for the method settings.
Do not run MSYS2 `pacman` under Wine; use the host MSYS2 installation and its existing
packages. This recipe validates MinGW clang builds and does not replace MSVC CI.
