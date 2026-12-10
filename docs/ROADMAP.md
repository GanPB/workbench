# Workbench 3D — Roadmap

The queue of work that is worth doing next, and why. `docs/STATUS.md` records what was done and
what it cost; this file records what is planned, in what order, and how each item will be verified.

**How to use it.** Take the first unchecked item. Move it to `docs/STATUS.md` when it lands and
delete it here; if it changes shape, edit it here first so the next session inherits the reasoning,
not just the title. A landed item is deleted rather than renumbered, so the numbers left below keep
the meaning they had in `docs/STATUS.md`.

**The ordering rule.** Correctness and the feedback loop come before content. Anything that puts
more of a user's work into our own files (the save format, export) needs the durability to match
before it ships.

| # | Task | Kind | Effort |
|---|---|---|---|
| 5 | A rectangle that crosses its face's edge is refused | kernel | L |
| 8 | Dimensions as model entities | product | M |
| 9 | Section planes | product | M |
| 10 | Sign the Windows builds | distribution | S–M |
| 12 | Component instancing | product decision | L |
| 13 | Undo deltas and picking acceleration | performance | L |
| 15 | Soften and smooth edges | rendering + kernel | M |

---

## 5. A rectangle that crosses its face's edge is refused — P1

**Why.** Session 213 made the refusal honest and session 236 widened the test for it, but the shape
is still not created. Drawing a rectangle past the edge of the face it started on is an ordinary
modelling move: today `addFace` says so and leaves the model alone.

**Also refused, same machinery.** A shape that only *touches* geometry is refused too, and session
245's probes show it is the same missing piece: a rectangle drawn beside a face, beside a recess
mouth, or a recess whose mouth's rim is split between two coplanar faces (a seam crossing the drawn
shape leaves each face owning part of the rim as a notch). In each case a seam already carries two
faces, and there is no step that gives the new face its own side by dissolving the coplanar pieces
around it.

**What (measured, session 249).** The crossing case already reaches `splitFaceByPolygon`, and its
arrangement does build the union — but the cell policy throws the overhang away: a cell that hangs
off an edge which already carries two faces is dropped (`liesOnAFullEdge`), because a third face on
that edge cannot be stored. So the wall is split where the shape crossed it, the part outside the
solid is lost, and `addFace` still reports success because the mesh did change. A probe over the
box from `addFaceReportsOnlyWhatItAdds` shows it: six faces become seven, the wall is two faces
covering only its old area, and the drawn rectangle's outside part is simply absent.

Creating the shape is therefore a decision before it is code. Either the new face is a **flap**: it
meets the solid along that line with its own copies of the boundary vertices, which is the pinch
push/pull has accepted since session 248 and which saves and reloads unchanged; or the half-edge
structure learns edges with more than two faces, which is a much larger change. The flap is the
smaller one and matches what the kernel already allows, but it means revisiting
`testShapeOverASolidEdgeIsCutAtTheEdge`, `testShapeTouchingAFaceBoundaryStaysWatertight` and the
`USER_GUIDE` sentence that promises the cut.

For the touching cases the face's opening first has to absorb the shape: the ring's hole becomes the
union outline of opening and shape, and the shape becomes a face of its own. `splitFaceByPolygon`
cannot do that today because the opening's loop is a disconnected component of its planar graph,
which is why it refuses the case outright.

**Where.** `src/kernel/mesh.cpp`, `src/model/document.cpp`, `src/tools/tools.cpp`
(`RectangleTool`).

**Verify.** `tools_test`'s `addFaceReportsOnlyWhatItAdds` already feeds the crossing shape and checks
that refusal is reported as refusal; the new case asserts the call succeeds, the two coplanar faces'
areas add up, and `validate` stays clean. For the touching cases: two adjacent rectangles on one
wall, a rectangle beside a recess mouth, and a recess mouth on a seam each assert success, exactly
one added face, and `validate` clean.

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

## 12. Component instancing — decision, not a task

**Why.** `Component` is currently an alias for `Group` (`src/model/document.h`), and
`docs/PROJECT_GUIDE.md` puts reusable instancing out of scope for v1. It is nonetheless the single biggest
productivity jump available: repeated objects, edited once. The model already keeps component
membership separate from groups, so the door was left open on purpose.

**Decision needed.** Whether Workbench 3D wants repeated geometry at all, or stays a sketch tool. If it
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

**Verify.** The ceilings from task 3, tightened once the work lands. `perf_test` now measures the
four costs on a 1,020-face model (session 235), so there is a baseline to tighten against.

---

## 14. A push through another solid is not noticed — P1

**Why.** Pushing a face of one solid into a *different* solid moves the face and its walls straight
through it: nothing merges, nothing refuses, nothing is recorded. Measured in session 249: a bar's
end face pushed 0.5 m through a separate block was accepted, the face count did not change, and the
cap ended up past the block. The model then holds two bodies overlapping in space, with faces
buried inside each other and volume counted twice, and later edits and picking have no way to know.

**What.** A guard on the push: if the swept wall would cross another solid's face, refuse with its
own status-line reason. Landing *on* another part's face or edge stays legal — that is the case
session 248 fixed — so the test is crossing, not contact. A real union is out of scope
(`PROJECT_GUIDE` rule 4, no CSG in the modeler's main path).

**Where.** `src/kernel/mesh.cpp` (`extrudeFace`, next to `wallSweepsIntoNeighbour`),
`PushPullRefusal`, `src/tools/tools.cpp` (the refusal text), `src/ui/SpanishText.cpp`.

**Verify.** A kernel test pushing one box's face into another asserts the refusal, the named reason,
and an unchanged model; the existing landing cases must keep passing; `perf_test`'s ceilings on a
1,020-face model say whether the extra test is affordable.

---

## 15. Soften and smooth edges — P1

**Why.** Every edge between two faces is drawn as a line and every face is shaded from its own
normal, so a curve is a faceted polygon: a 24-segment circle shows 24 seams and 24 steps in the
shading. Curves are polylines by design (`PROJECT_GUIDE` rule 5), so the facets are real geometry;
what is missing is a way to say "these facets are one surface", after which the seams are hidden and
the shading runs across them. This is SketchUp's soften/smooth, and it is the feature that makes
drawn curves look drawn rather than chopped.

**What.** A per-edge flag. A softened edge is not drawn, and the normals of the vertices it joins are
averaged when the vertex buffer is packed, so the light does not step there. The cost is not the
drawing: the flag has to survive a topology rebuild, and `rebuildFromLoops` makes new half-edges on
every edit, so the flag has to be keyed to the edge as a vertex pair (or carried through the rebuild
explicitly) rather than kept on a half-edge. It also needs a command to set and clear it on the
selected edges (undoable, like every other mutation), a threshold so that softening a box does not
round its 90° corners into mush, a context-menu entry and a key for it, and a save-format field that
defaults to "hard" so existing files reload with the shape they were drawn with. Once the flag
exists, circles and arcs can be created with their segments already softened, which is the case the
feature is for.

**Where.** `src/kernel/mesh.h`/`.cpp` (edge records, the flag, the rebuild), `src/model/document.cpp`
(command and edge selection), `src/render/MeshRenderer.cpp` (normal packing), `src/render/Viewport.cpp`
(edge pass and the menu), `src/io/document_io.cpp`, `src/ui/SpanishText.cpp`, `docs/USER_GUIDE.md`.

**Verify.** A kernel test that softening an edge leaves the triangles, the volume and `validate()`
untouched and that the flag survives an edit that rebuilds the half-edges; `io_test` for the round
trip and for an old file loading hard; `screenshot_check` on a cylinder for a shading gradient with no
seam, which is the visual the feature exists for.

---

## Not planned

Kept here so the same ground is not re-argued: textures and a material library, sun and shadows,
follow-me, constraints and parametric history, `.skp` import, a plugin API, multi-document tabs,
cloud storage and collaboration, an organic/NURBS modeller. Each is either a second engine or a
distraction from the draw → extrude → assemble loop that `docs/PROJECT_GUIDE.md` §1 defines.
