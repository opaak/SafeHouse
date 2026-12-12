# Upstream Merge and the Fork's Features on Vulkan — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Bring FridiNaTor1/SafeHouse `main` (126 commits since fork `fc633a8`) into opaak/SafeHouse `graphics-quality` and make every fork feature work on the Vulkan renderer as on OpenGL.

**Architecture:** Three merges in upstream's release order (0.2 → 0.3 → `main`), each delivered as a git bundle and built by Actions before the next. Upstream's Vulkan renderer is a GL-on-Vulkan layer (`platform/vulkan/gl_vulkan.cpp`, glad loads its `ProcAddress`), so the fork's `render.cpp` GL code is kept; the layer gains the GL entry points the fork calls, and the fork's shader programs join the build-time SPIR-V table (`cmake/vulkan_shaders.py`). Coverage tests in the style of upstream's `tools/sly1-metal-gl-coverage.py` pin both.

**Tech Stack:** C++20 (GCC/Clang/llvm-mingw), OpenGL 4.3 via glad, Vulkan 1.3 layer, GLSL → SPIR-V with glslang (CI), Python 3 tools, CMake/ctest, GitHub Actions.

**Spec:** `docs/superpowers/specs/2026-12-12-upstream-merge-vulkan-design.md`

## Global Constraints

- Every fork feature keeps working on OpenGL; none may disappear silently on Vulkan (the debug menu says when one is unavailable on the current renderer).
- The user's existing settings and saves survive: a fork `Saves/system_settings.dat` of versions 20–25 (fork numbering) migrates to `Settings.ini` with every fork option kept.
- Where upstream and the fork solve the same thing differently, the fork's current look and behaviour stay the default and upstream's becomes an option, unless they merge with no visible change.
- Sly 2: Shift+F1 = free camera from its last spot (fork); upstream's Freeze Camera moves to **Ctrl+F1**. Sly 1 and Sly 3 keep upstream's Shift+F1.
- Fork default renderer is **OpenGL** (`renderer = 2`) from Task 1 until Task 9; then Auto (`0`, Vulkan with OpenGL fallback).
- Windows (llvm-mingw) and Linux builds must pass in Actions; other platforms may be left out of the fork's workflow.
- No game assets (Sly 4 models, game textures) in the repo.
- Delivery: merges as git bundles (`git fetch <bundle> <branch>` + `git merge --ff-only FETCH_HEAD`), other changes as `git format-patch` files numbered from 0089; the user applies them in PowerShell, one command per line.

## Review Focus

1. A fork `system_settings.dat` of v20/v21/v22 is read with **upstream's** v20–22 layout (the numbers collide) → options scrambled. Expected: fork layouts for 20–25. Test in Task 2.
2. A `Settings.ini` already written by an upstream build (the user once ran upstream's Update) lacks the fork's keys → the fork's options must take their defaults, not zero. Test in Task 2.
3. The local clone lacks the `Sly1` submodule after the 0.3 merge → the user's next `git am` or build breaks. Expected: the bundle instructions include `git submodule update --init`; Task 4 verifies the build from a fresh clone.
4. Vulkan fails to start and falls back to OpenGL mid-start → the fork's GL objects (shadow maps, lamp views) must be made on the renderer that actually runs. Test in Task 7 (selftest with the fallback forced).
5. A release zip extracted over the clone rewrites tracked files (README) → `git am` refuses. Expected: every delivery message tells the user `git checkout -- README.md` when that refusal appears (instruction only, no code).

---

### Task 1: Merge upstream 0.2 (`e0e1f05`) into the fork

**Files:**
- Modify (conflicts): `platform/system_settings.h`, `Sly2-Release/render.cpp`, `render.h`, `game.cpp`, `debugmenu.cpp`, `main.cpp`, `menu.cpp`, `gl.cpp`, `glob.{h,cpp,vert,geom,frag}`, `display.{h,cpp}`, `frontend.cpp`, `emitter.cpp`, `hudwidget.cpp`, `pickup.cpp`, `porttext.cpp`, `vault.cpp`, `texmod.{h,cpp}`, `launcher/ui/settings_page.h`, `.github/workflows/build.yml`, `docs/{FEATURES,DEBUG-MENU}.md` (whichever of these conflict at `e0e1f05`)
- Modify: `platform/debug_freeze.h` (Sly 2's freeze key), `Sly2-Release/debugmenu.cpp`

**Interfaces:**
- Produces: branch `merge-0.2` = fork + `e0e1f05`, compiling on Linux and Windows; `cane::debugmenu::kKeyFreezeCamSly2 = "Ctrl+F1"`.

- [ ] **Step 1:** `git checkout -b merge-0.2 fork && git merge e0e1f05`; list conflicts.
- [ ] **Step 2:** Resolve each conflict keeping both sides' behaviour. `render.cpp`/`game.cpp`: the fork's passes (world/lamp shadows, masks, outlines, post, Treasure Sense, props draws, GPU timers) stay in the frame in their current order around upstream's new code. `system_settings.h`: leave both sides' fields for now; Task 2 renumbers.
- [ ] **Step 3:** Sly 2 Freeze Camera: add `kKeyFreezeCamSly2 = "Ctrl+F1"` in `platform/debug_freeze.h`; Sly 2's key handling (`debugmenu.cpp` F1 branch) triggers freeze on Ctrl+F1 and the fork's last-spot free camera on Shift+F1; the menu row label uses the Sly 2 constant. `docs/DEBUG-MENU.md` lists both.
- [ ] **Step 3b:** Upstream's FSR 1 upscaling against the fork's scale/sharpen post passes: the fork's chain stays the default; FSR is chosen by upstream's own upscaling option, and when it is on the fork's scale/sharpen pass is skipped (one upscaler at a time).
- [ ] **Step 4:** `.github/workflows/build.yml`: upstream's file with only `version`, `linux`, `windows`, `release` jobs (drop the rest and their `needs`).
- [ ] **Step 5:** Verify: `g++ -std=c++20 -fsyntax-only` on every conflicted `.cpp` (include flags as in this repo's previous checks); Linux configure+build of `Sly2-Release` if dependencies fetch, else syntax only. Expected: no errors.
- [ ] **Step 6:** Commit the merge.

### Task 2: One settings layout: fork fields in `Settings.ini`, fork `.dat` migration

**Files:**
- Modify: `platform/system_settings.h`, `platform/sly2_settings.h`, `launcher/ui/settings_page.h`
- Test: `Sly2-Release/settings_test.cpp` (`--settings-selftest`)

**Interfaces:**
- Consumes: Task 1's tree.
- Produces: `SystemSettings` with upstream's fields at upstream's offsets followed by the fork's (shadows, AO, lamp shadows, outlines, post, `returnToSafeHouse`, …) appended; `kVersion = 26`; `legacy::ForkV20`…`ForkV25` snapshots; `Settings.ini` keys for every fork field (section `[Graphics]` for render options, `[Gameplay]` for `ReturnToSafeHouse`), with the fork's current defaults.

- [ ] **Step 1: Write the failing tests** in `settings_test.cpp`:
  - `ForkDatV25Migrates`: write a `system_settings.dat` with the fork's v25 header and payload (fork's `SystemSettings` as of `fc633a8`/`3aa383d`, `returnToSafeHouse = 1`, `lampShadows = 2`, one non-default per fork field), no INI; load → INI written; every fork field equals what was written; `renderer == 2`.
  - `ForkDatV20..V24Migrate`: same for each older fork version (fields absent from that version take fork defaults).
  - `UpstreamIniWithoutForkKeys`: an INI holding only upstream's keys → each fork field equals its default (e.g. `lampShadows == 4`, `returnToSafeHouse == 0`).
  - `ForkKeysRoundTrip`: set every fork field to a non-default, write INI, read back, `SameSystem`.
- [ ] **Step 2:** Run `Sly2-Release --settings-selftest` (or the header-only test compiled with a stub `main` here). Expected: the four tests FAIL.
- [ ] **Step 3:** Implement: fork fields appended after upstream's last field; `kVersion = 26`; `.dat` load branches 20–25 read the fork layouts (`legacy::ForkV20..25`, copied from the fork's header); INI schema entries with fork defaults; `renderer` default `2` (OpenGL) in the fork (Global Constraints). Launcher settings page: fork toggles kept, upstream's renderer selector kept.
- [ ] **Step 4:** Run the self-test. Expected: all pass, including upstream's existing ones.
- [ ] **Step 5:** Commit. Then deliver Tasks 1–2 as bundle `safehouse-0.2.bundle` (`fork..merge-0.2`), with the user's apply commands; wait for the Actions result and the user's in-game check (settings kept, features on OpenGL).

### Task 3: Merge upstream 0.3 (`ee00be5`)

**Files:** conflicts at `ee00be5`; `Sly1-Release/` removed (Sly 1 is the `Sly1` submodule); `.gitmodules`.

**Interfaces:** Produces branch `merge-0.3`.

- [ ] **Step 1:** `git checkout -b merge-0.3 merge-0.2 && git merge ee00be5`; resolve as in Task 1. The fork's `Sly1-Release/save.cpp` change (fork settings tests) is dropped with the folder; its fork-field checks already live in Task 2's tests.
- [ ] **Step 2:** Upstream's 0.3 outline fix ("outlines stay solid in front of water and light") against the fork's see-through mask: keep the fork's mask as default; upstream's path behind a `[Graphics] OutlineCover` option (`0` fork mask, `1` upstream). Add the key to Task 2's round-trip test and run it.
- [ ] **Step 3:** Verify: fresh clone of `merge-0.3` + `git submodule update --init` + syntax checks of conflicted files. Expected: no errors.
- [ ] **Step 4:** Commit; deliver bundle `safehouse-0.3.bundle` with `git submodule update --init` in the instructions; wait for Actions and the user.

### Task 4: Merge upstream `main` (`1479a86`)

- [ ] **Step 1:** `git checkout -b merge-main merge-0.3 && git merge up`; resolve as before.
- [ ] **Step 2:** Verify as Task 3 Step 3; run `--settings-selftest`.
- [ ] **Step 3:** Commit; deliver bundle `safehouse-main.bundle`; wait for Actions and the user. After this, `graphics-quality` = fork + all upstream.

### Task 5: Coverage tests for the fork's GL calls and programs

**Files:**
- Create: `tools/sly2-vulkan-gl-coverage.py`, `tools/sly2-vulkan-programs-coverage.py`
- Modify: `CMakeLists.txt` (two `add_test` entries beside `sly1-metal-gl-coverage`)

**Interfaces:**
- Produces: `sly2-vulkan-gl-coverage.py --source REPO [--list]` → exit 1 listing every `gl*` function named in `Sly2-Release/*.cpp` (comments and strings stripped, as the Sly 1 tool does) that `kProcs` in `platform/vulkan/gl_vulkan.cpp` does not map; `sly2-vulkan-programs-coverage.py --source REPO` → exit 1 listing every `(vertex, geometry, fragment)` file triple passed to `GLSHADER::Init`/`FInit` in `Sly2-Release/*.cpp` that no `PROGRAMS` entry of `cmake/vulkan_shaders.py` covers.

- [ ] **Step 1:** Write both tools; register as ctest `sly2-vulkan-gl-coverage`, `sly2-vulkan-programs-coverage`.
- [ ] **Step 2:** Run on `merge-main`. Expected: FAIL; the GL list contains `glPolygonOffset`, `glCopyImageSubData` (if the layer lacks it), `glFramebufferTexture`, `glTextureView`, `glTexImage3D`, `glGetQueryObjectiv`, `glUniform3i`; the program list contains the fork's programs (lsdepth, lsapply, wsapply, wsdebug, smdepth, shadowmap, shadowsoft, tmask, outline, ghost, xrayglow, charmask, ao, aoapply, bloomdown, bloomup, fxaa, grade, sharpen, scale and any other the scan finds).
- [ ] **Step 3:** Commit (the tests stay failing until Tasks 6–7).

### Task 6: The Vulkan layer gains the fork's GL calls

**Files:**
- Modify: `platform/vulkan/gl_vulkan.cpp` (entry points + `kProcs`)
- Create: `Sly2-Release/vkgl_selftest.cpp`; Modify: `Sly2-Release/main.cpp` (`--vkgl-selftest`), `CMakeLists.txt` (`add_test(NAME sly2-vkgl COMMAND Sly2-Release --vkgl-selftest)`, Linux CI has `mesa-vulkan-drivers`)

**Interfaces:**
- Consumes: `CaneVk::Initialize(window, Options{visible = false}, &err)`, `CaneVk::ProcAddress`.
- Produces: GL behaviour equal to OpenGL's for: `glPolygonOffset(factor, units)` with `GL_POLYGON_OFFSET_FILL` (depth bias, part of the pipeline/dynamic state); `glCopyImageSubData` for 2D depth and colour textures, sub-rectangles included; `glFramebufferTexture` of a cube map / array texture (layered rendering via `gl_Layer` in a geometry shader); `glTextureView` of one cube in a cube-map array; `glTexImage3D` (3D colour LUT); `glGetQueryObjectiv` (`GL_QUERY_RESULT_AVAILABLE`, `GL_QUERY_RESULT`) for `GL_TIME_ELAPSED`; `glUniform3i`.

- [ ] **Step 1: Write the failing self-test** `--vkgl-selftest` (headless, `visible = false`; exits 77 = skipped when no Vulkan device): for each call above a tiny scene and a `glReadPixels` check, e.g. `PolygonOffsetWinsTie` (two coplanar quads, the second with offset (-1,-64) and `GL_GREATER`: its colour visible), `CopySubRect` (copy a 16×16 region at (32,48) of a 128² depth texture; the rest unchanged), `LayeredCubeFaces` (geometry shader writes face i colour i to a cube via `glFramebufferTexture`; each face reads back its colour), `ViewOfArrayCube`, `Lut3D`, `TimerQueryAvailable` (result available within 3 frames, > 0), `Uniform3iReaches`.
- [ ] **Step 2:** Run (locally: exit 77 if no device; in Linux CI: FAIL listing the missing calls).
- [ ] **Step 3:** Implement each entry point in the layer and add it to `kProcs`.
- [ ] **Step 4:** Run `sly2-vulkan-gl-coverage` (expected PASS) and push to CI for `sly2-vkgl` (expected PASS on lavapipe).
- [ ] **Step 5:** Add a fallback case: `SLY2N_VKFAIL=1` forces OpenGL during start; `--vkgl-selftest` then reports "OpenGL" and the fork's shadow-map objects are made on it (Review Focus 4).
- [ ] **Step 6:** Commit.

### Task 7: The fork's shaders in the SPIR-V table

**Files:**
- Modify: `cmake/vulkan_shaders.py` (`PROGRAMS`), the fork's shader files where Vulkan GLSL needs it (e.g. `gl_Layer`, sampler arrays), `Sly2-Release/gl.cpp` only if a program's variant key differs.

- [ ] **Step 1:** Add one `PROGRAMS` entry per program the coverage tool listed (key, vert, geom, frag, defines, `SLY2`); the fork's edits to `glob.*`/`celborder.vert` are already in the shared sources, so every upstream glob variant (bindless, pull, pullvol, multiview) builds them.
- [ ] **Step 2:** Run `sly2-vulkan-programs-coverage` → PASS; run `vulkan_shaders.py` in CI (glslang) → every program compiles.
- [ ] **Step 3:** Commit; deliver Tasks 5–7 as patches.

### Task 8: Each fork feature on Vulkan, with a renderer note

**Files:**
- Modify: `Sly2-Release/debugmenu.cpp` (a line per feature row: "(Vulkan: not available)" when its check fails), `render.cpp` (any GL path the self-test or the user's check shows wrong), `docs/FEATURES.md` (a Vulkan column)

- [ ] **Step 1:** Write the user's check list (one line each, what to look at): world shadows and the shadow-caster overlay; lamp shadows; AO; outlines in front of water (both `OutlineCover` values); character mask (no shadow on Sly); post chain (bloom, FXAA, grade, sharpen, scale); Treasure Sense glow; Shadow Cloak look and freeze; texture picker copy and model export (glReadPixels and texture readback); props placement and swell; trophy view and boss items; GPU timer line.
- [ ] **Step 2:** The user runs it on Vulkan; each failure gets a failing `--vkgl-selftest` case reproducing the GL usage, then the layer or `render.cpp` fix, then PASS. Deliver fixes as patches.
- [ ] **Step 3:** Rows that still fail show "(Vulkan: not available)"; commit.

### Task 9: Vulkan as the fork's default

- [ ] **Step 1:** Change Task 2's `ForkDatV25Migrates` expectation to `renderer == 0`; run → FAIL.
- [ ] **Step 2:** Default `renderer = 0` (Auto) for new and migrated settings; an existing INI's explicit choice is kept.
- [ ] **Step 3:** Run `--settings-selftest` and `--renderer-selftest` → PASS; commit; deliver as a patch.
