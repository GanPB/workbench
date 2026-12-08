# Workbench — Roadmap

The queue of work that is worth doing next, and why. `docs/STATUS.md` records what was done and
what it cost; this file records what is planned, in what order, and how each item will be verified.

**How to use it.** Take the first unchecked item. Move it to `docs/STATUS.md` when it lands and
delete it here; if it changes shape, edit it here first so the next session inherits the reasoning,
not just the title.

**The ordering rule.** Correctness and the feedback loop come before content. Anything that puts
more of a user's work into our own files (the save format, export) needs the durability to match
before it ships.

| # | Task | Kind | Effort |
|---|---|---|---|
| 1 | Atomic document saves | correctness | S |
| 2 | A screenshot check for the shell | feedback loop | M |
| 3 | A large-model performance guard | feedback loop | S |
| 4 | `Document::addFace` reports faces it did not add | correctness | M |
| 5 | A rectangle that crosses its face's edge is refused | kernel | L |
| 6 | Export STL and OBJ | product | S |
| 7 | Register the `.wb` file type | packaging | S |
| 8 | Dimensions as model entities | product | M |
| 9 | Section planes | product | M |
| 10 | Sign the Windows builds | distribution | S–M |
| 11 | Publish checksums with each release | distribution | S |
| 12 | Component instancing | product decision | L |
| 13 | Undo deltas and picking acceleration | performance | L |
| 14 | Raster assets at the display's pixel ratio | polish | S |

---

## 1. Atomic document saves — P0

**Why.** `saveDocumentFile` opens the target with `std::ios::trunc`, so from the first byte written
until the last, the only copy of the document is incomplete. Auto-save writes to the live file every
few minutes by default, which puts that window on a timer rather than on a deliberate Save.
`MainWindow::keepPreviousVersion` copies the file to `.bak` before an auto-save, so a corrupted
write is survivable — but manual saves make no backup, and nothing in the File menu reaches the one
that exists.

**What.** Write to `path + ".tmp"` in the same directory, then rename over `path`. On NTFS and POSIX
alike that is an atomic replace, and the truncation window disappears. Keep the `.bak` copy on
auto-save; consider taking it on manual saves too, or (better) offer `File > Recover Previous
Version…` so the copy that already exists can be found without a file manager.

**Where.** `src/io/document_io.cpp` (`saveDocumentFile`), `tests/io_test.cpp`,
`src/ui/MainWindow.cpp` (`saveCurrent`, `autoSave`, `keepPreviousVersion`).

**Verify.** `io_test`: saving over an existing file leaves the old content intact when the write
fails part-way (inject a failure or write to a directory made read-only), and the document reloads
byte-identically afterwards. No Qt needed for the first half.

---

## 2. A screenshot check for the shell — P0

**Why.** The most repeated sentence in `docs/STATUS.md` is some form of "not judged on a display". The
startup logo is the proof: it was misaligned for three sessions of code review and only showed up
when it was rendered (session 231). Every UI change currently ships unseen.

**What.** A check that renders the shell offscreen and writes PNGs: the start window, the main window
with a small document, the properties and collections panels, a preferences page. Compare against
stored goldens (a tolerance of a few levels per channel, since antialiasing shifts between Qt
versions), or — as a first step, if goldens prove noisy — just keep the PNGs as CI artifacts so a
human can look. `ui_test` already builds both windows and calls `QWidget::grab()`; a temporary
version of this produced the startup-tile measurement in session 231.

**Where.** New `tests/screenshot_check.cpp` (or a section of `tests/ui_test.cpp`), `CMakeLists.txt`,
`.github/workflows/ci.yml` (`upload-artifact`).

**Verify.** The check fails when a golden differs and passes on a no-op change. Seed the goldens from
a run that was actually looked at.

---

## 3. A large-model performance guard — P0

**Why.** `perf_test` adds faces to a bare grid, which is the cheapest case there is. Picking still
scans every face and undo keeps one deep copy of the whole model per edit, so both costs are linear
in the model and neither is measured at a size a user would notice.

**What.** A scene of a few thousand faces (a grid of boxes is enough), with ceilings on: adding one
face, picking one face, one undo step, and one push/pull. Print the numbers, as `perf_test` already
does, so a trend is visible in CI logs. Keep the ceilings loose — this is a tripwire, not a target.

**Where.** `tests/perf_test.cpp`.

**Verify.** The suite fails if any of the four doubles. Record the first numbers in `docs/STATUS.md` so
the next session has a baseline.

---

## 4. `Document::addFace` reports faces it did not add — P0

**Why.** Recorded as still open in sessions 214 and 216: a rectangle lying in a wall's plane above a
box is reported as added while the face count and total area stay the same, and the split path
accepts a face it only touches along an edge. That is what hid a missing face from the rectangle
tool and sent a user into a hole.

**What.** Make `addFace` honest: it returns true only when the model gained a face (or an existing
one genuinely covers the patch), and the split path refuses an edge-only contact.

**Where.** `src/model/document.cpp` (`addFace`, `splitFaceByPolygon`), `tests/tools_test.cpp`.

**Verify.** A tool test for the wall-plane rectangle: the call reports failure, or the face exists
afterwards. Assert the face count and total area, not just the return value.

---

## 5. A rectangle that crosses its face's edge is refused — P1

**Why.** Session 213 made the refusal honest, but the shape is still not created. Drawing a
rectangle past the edge of the face it started on is an ordinary modelling move.

**What.** Split the face along the crossing edge and add the outside part, which is `mergeCoplanar`
plus `splitFaceByPolygon` work in the kernel.

**Where.** `src/kernel/mesh.cpp`, `src/model/document.cpp`, `src/tools/tools.cpp`
(`RectangleTool`).

**Verify.** `tools_test`: a rectangle half on a face and half off it produces two coplanar faces
whose areas add up, and `validate` stays clean.

---

## 6. Export STL and OBJ — P1

**Why.** Today geometry cannot leave Workbench except as a screenshot. For a tool whose whole loop is
draw → extrude, exporting for a 3D printer or another program is the payoff, and it is the cheapest
real feature on this list: `wb::triangulate()` already hands back triangles.

**What.** `File > Export…` with STL (binary) and OBJ. Export the whole model, in metres, with the
option to export only the selection later. Export-only keeps the project clear of the "not a
parametric CAD system" line — no importer.

**Where.** New `src/io/export_mesh.h/.cpp` (Qt-free, stream-based like `document_io`),
`src/ui/MainWindow.cpp`, `tests/io_test.cpp`.

**Verify.** `io_test` writes a two-face model to STL and OBJ, parses the bytes back, and checks the
triangle count and that the bounding box matches `Document::bounds`. A round trip through a
throwaway parser is enough; no external library.

---

## 7. Register the `.wb` file type — P1

**Why.** `startupProject()` already opens a path handed to it on the command line, and the Linux
desktop entry exists, but nothing tells either operating system that a `.wb` file belongs to us. So
double-clicking a project does nothing, which reads as "unfinished" more loudly than a missing tool.

**What.** A MIME definition (`application/x-workbench`) installed on Linux with `MimeType=` added to
the desktop entry and `Exec=workbench %f`; on Windows, registry keys in the NSIS installer (ProgID,
`.wb` extension, default icon from the exe) with the uninstaller removing them.

**Where.** New `resources/linux/workbench.xml`, `resources/linux/workbench.desktop`, `CMakeLists.txt`
(install rules and `CPACK_NSIS_*`), `docs/USER_GUIDE.md`.

**Verify.** On Linux: `xdg-mime query default application/x-workbench` after `cmake --install`.
On Windows: right-click a `.wb` file and check the Open With entry, then uninstall and check it is
gone.

---

## 8. Dimensions as model entities — P1

**Why.** The tape measure leaves a guide line, but nothing persistent and editable. A tool that sells
measuring should keep the measurement: an annotation that stays with the model, follows the project
unit, and can be selected and deleted. SketchUp needs a plugin for this; here it is mostly a render
change plus one new entity.

**What.** A `Dimension` entity: two anchors, an offset, a displayed length. Created from the tape
measure or a new tool; drawn like the tape's label today; saved in the document (which means a
format version bump — `kFormatVersion` and a `version < N` guard in the loader, as the loader already
does for every entry type).

**Where.** `src/model/document.h/.cpp`, `src/io/document_io.cpp`, `src/render/Viewport.cpp`
(`paintGL` labels), `src/tools/tools.cpp`.

**Verify.** `io_test` round-trips a dimension; `tools_test` checks the displayed length follows a
unit change without moving the geometry.

---

## 9. Section planes — P2

**Why.** Listed as out of scope in `docs/PROJECT_GUIDE.md`, but it is a clip plane in the shader plus a
slider, and it is how people show the inside of a model. It buys more than shadows, styles or
textures for the same effort.

**What.** One axis-aligned (or face-aligned) clipping plane, applied in the model shader, with a
toggle and a slider. Reference geometry (grid, guides) stays visible. Not saved with the document
at first.

**Where.** `src/render/MeshRenderer.cpp` (uniform and `discard`), `src/render/Viewport.cpp`,
`src/ui/MainWindow.cpp` (View menu).

**Verify.** `render_smoke`: render a box with the plane through the middle and sample pixels on both
sides, the same way the grid and axes are checked.

---

## 10. Sign the Windows builds — P1

**Why.** Every download shows a SmartScreen warning, which costs more first-time users than any
feature on this list wins back. `docs/RELEASING.md` already lists this as a known gap.

**What the situation actually is (checked November 2026).**

- **EV no longer bypasses SmartScreen.** Microsoft's Trusted Root Program removed the EV-specific
  OID in 2024; reputation now accrues from the file hash *and* the publisher identity on the
  certificate. No certificate type grants instant trust, so paying EV prices for a desktop app is no
  longer justified.
- **Signing still matters**, because a consistent publisher identity lets reputation carry from one
  release to the next. Unsigned files rebuild it from zero for every new hash.

| Option | Cost | Notes |
|---|---|---|
| **SignPath Foundation** | free | For OSI-licensed OSS with no proprietary parts. Publisher shows as "SignPath Foundation", and each release needs manual approval — not unattended CI. |
| **Certum open-source certificate** | ~€49–69/yr | Publisher shows as "Open Source Developer". No official unattended signing path (card or SimplySign). |
| **Azure Artifact Signing** (formerly Trusted Signing) | ~$9.99/mo | No hardware token, OIDC from GitHub Actions, publisher is the maintainer's legal name. **Geography:** organisations in the US, Canada, EU and UK; individuals in the US and Canada only — so not available to an individual maintainer in Argentina. |
| **SSL.com OV + eSigner** | ~$309 in year one | Unattended signing, but needs a long-lived secret (and a TOTP seed) in CI secrets. |
| **Microsoft Store (MSIX)** | free | Store re-signs; no warnings for Store installs. Needs a listing and MSIX packaging, and does nothing for the `.exe` downloaded from GitHub. |

**Recommended order.** Apply to **SignPath Foundation** first: free, no identity paperwork, no
long-lived credential in CI, and the trade-offs (their name, a manual approval per release) are
acceptable for a project that tags a release by hand anyway. Fall back to Certum's open-source
certificate if unattended signing becomes necessary, and to Azure Artifact Signing only through a
registered company in an eligible country.

**Where.** `.github/workflows/ci.yml` (`installer` job), `docs/RELEASING.md`. The policy statement
the application asks for is already written: `docs/CODE_SIGNING.md`.

**State.** The workflow is wired and inert: it uploads `workbench.exe`, has it signed, copies the
signed file back before CPack, then signs and verifies the installer, with every step conditional on
`vars.SIGNPATH_ORGANIZATION_ID`. The application was submitted on 8 December 2026 and is under review;
the ordered steps for the day it is accepted are in `docs/CODE_SIGNING.md`. What remains after that is
the dashboard setup, the repository values and a first approved release.

**Verify.** `signtool verify /pa /v` on the built installer in the job, and a download that no longer
shows the warning — the second half can only be checked by hand over the following releases, since
reputation builds slowly.

---

## 11. Publish checksums with each release — P1

**Why.** Until the binaries are signed, a checksum file is the only thing a cautious user can check,
and it costs one line in the release job. `docs/RELEASING.md` names the gap.

**What.** `sha256sum` every artefact into `SHA256SUMS.txt` and upload it beside them; link it from
the README next to the download links.

**Where.** `.github/workflows/ci.yml` (`release` job), `README.md`.

**Verify.** The file is in the Release, and its hashes match the downloaded artefacts.

---

## 12. Component instancing — decision, not a task

**Why.** `Component` is currently an alias for `Group` (`src/model/document.h`), and
`docs/PROJECT_GUIDE.md` puts reusable instancing out of scope for v1. It is nonetheless the single biggest
productivity jump available: repeated objects, edited once. The model already keeps component
membership separate from groups, so the door was left open on purpose.

**Decision needed.** Whether Workbench wants repeated geometry at all, or stays a sketch tool. If it
does, this is a multi-session kernel and document change (definition, instances, transforms,
selection through instances, save format) and should be planned as its own milestone rather than
slipped into a session.

---

## 13. Undo deltas and picking acceleration — performance debt

**Why.** Already recorded in `docs/STATUS.md` as the deferred fix: undo keeps one deep copy of the whole
model per edit, and picking scans every face. Both are fine at today's model sizes and both will
bite once a model has a few thousand faces.

**What.** Per-command undo deltas (the command already knows what it changed), and a picking
acceleration structure (uniform grid or BVH over faces).

**Verify.** The ceilings from task 3, tightened once the work lands.

---

## 14. Raster assets at the display's pixel ratio — polish

**Why.** The startup tile renders a 46 px pixmap into a 58 px label at a device pixel ratio of 1, so
on a scaled display Qt upscales it and the mark softens. The window icons and cursor bitmaps are in
the same position.

**What.** Render each raster asset at `devicePixelRatio` (and rebuild on `screenChanged`), or use the
vector source where one exists.

**Verify.** A screenshot check (task 2) run at a device pixel ratio of 2.

---

## Not planned

Kept here so the same ground is not re-argued: textures and a material library, sun and shadows,
follow-me, constraints and parametric history, `.skp` import, a plugin API, multi-document tabs,
cloud storage and collaboration, an organic/NURBS modeller. Each is either a second engine or a
distraction from the draw → extrude → assemble loop that `docs/PROJECT_GUIDE.md` §1 defines.
