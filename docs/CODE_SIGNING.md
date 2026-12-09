# Code signing policy

What Workbench 3D signs, with whom, and how a download can be checked. This page is the project's
code-signing policy statement: it is what the [SignPath Foundation](https://signpath.org) application
asks for, and it is meant to be read by anyone who downloads a build.

**Current state:** the application to the SignPath Foundation was submitted on 8 December 2026 and is
under review. The builds are unsigned until it is accepted, but the CI wiring is already in place and
inert. When the acceptance email arrives, follow [After acceptance](#after-acceptance-in-order).
`docs/ROADMAP.md` task 10 tracks the rest.

## What is signed

| Artefact | Where it comes from |
|---|---|
| `Workbench-<version>-win64.exe` — the NSIS installer | The `installer` job of `.github/workflows/ci.yml`, on a `v*` tag or a push to `main` |
| `workbench.exe` — the application inside the installer | The same build, from the same commit |

Windows x64 only, for now. The Linux archives are not signed; their integrity is covered by
`SHA256SUMS.txt` once roadmap task 11 lands.

## Who signs, and what the signature says

The certificate is issued to the **SignPath Foundation**, not to the maintainer, so the publisher on
the signature reads "SignPath Foundation". Signing happens on SignPath's infrastructure, with the
private key held in their HSM; this repository never holds a signing key.

Binaries are only ever signed from the project's own GitHub Actions workflow. Nothing built on a
maintainer's machine, and no artefact uploaded by hand, is signed.

## Who approves

Every signing request is approved by the maintainer, [@GanPB](https://github.com/GanPB), by hand, in
the SignPath dashboard. There is no automatic approval, so a signing request that the maintainer did
not start is not signed.

## How to verify a download

Windows:

```powershell
Get-AuthenticodeSignature .\Workbench-1.0.2-win64.exe | Format-List Status, SignerCertificate
```

or, with the Windows SDK installed:

```bat
signtool verify /pa /v Workbench-1.0.2-win64.exe
```

The signature should read `Status: Valid` and name SignPath Foundation as the signer. A signature
that is missing, or one that names anyone else, is not a Workbench 3D build.

## What this policy rules out

- No build is signed that is not produced by this repository's CI from a commit in the repository.
- No telemetry, no update check, no network access of any kind: Workbench 3D does not send data
  anywhere, so there is nothing to declare to a user and nothing to switch off. `docs/PRIVACY.md`
  spells out what stays on the machine.
- No third-party binaries are re-signed. The Qt libraries that `windeployqt` puts beside the
  executable keep whatever signatures they ship with.

## Setting up signing

The `installer` job signs when these repository values exist, and skips every signing step when they
do not, so the job keeps producing an unsigned installer in the meantime.

| Kind | Name | What it holds |
|---|---|---|
| Variable | `SIGNPATH_ORGANIZATION_ID` | the GUID under *Organization settings* |
| Variable | `SIGNPATH_PROJECT_SLUG` | `workbench` |
| Variable | `SIGNPATH_SIGNING_POLICY_SLUG` | `release-signing` |
| Variable | `SIGNPATH_PROGRAM_ARTIFACT_CONFIG` | the configuration that names `workbench.exe`, e.g. `programs` |
| Variable | `SIGNPATH_INSTALLER_ARTIFACT_CONFIG` | the configuration that names `Workbench-*-win64.exe`, e.g. `installer` |
| Secret | `SIGNPATH_API_TOKEN` | the API token of the CI user, from *Users and groups* |

In the SignPath dashboard the project needs, beyond the values above: a signing policy with the
maintainer as its approver, the two artifact configurations, and a trusted build system link to
`GanPB/workbench-3d` under GitHub.com. Let SignPath **generate** each artifact configuration from a
sample artefact — hand it a built `workbench.exe` and a built installer — rather than writing the XML
by hand; the schema is theirs and changes with their releases.

Each request waits for approval in the dashboard, so a signed release has two pauses: one after the
build, for the executable, and one after `cpack`, for the installer. The two approvals are the
release's manual gate, and the job fails rather than publishing an artefact whose signature is
missing or invalid.

## After acceptance, in order

The steps are ordered because the last ones depend on the first: setting the repository variables
before the dashboard exists makes every push to `main` fail at the signing step.

**In the dashboard** (`app.signpath.io`):

- [ ] Accept the organisation invitation from the acceptance email
- [ ] Copy the **Organization ID** (a GUID) from *Organization settings*
- [ ] Create the project: slug `workbench`
- [ ] Create the signing policy `release-signing` with the maintainer as approver
- [ ] Create the artifact configuration for the executable (suggested slug `programs`): upload a
      built `workbench.exe` as the sample and let SignPath **generate** it, then check that it selects
      `workbench.exe` and signs it
- [ ] Create the artifact configuration for the installer (suggested slug `installer`): same, with a
      built `Workbench-<version>-win64.exe` — the one on the Releases page will do
- [ ] Connect the trusted build system: GitHub.com, repository `GanPB/workbench-3d`
- [ ] Create the CI user and generate an API token

**In this repository** (Settings → Secrets and variables → Actions):

- [ ] Add the secret `SIGNPATH_API_TOKEN`
- [ ] Add the five variables from the table above. Adding `SIGNPATH_ORGANIZATION_ID` is what switches
      signing on, so add it last

**Prove it works**, before involving a release:

- [ ] Actions → *build* → *Run workflow* on `dev`
- [ ] Approve the two signing requests as they arrive in the dashboard
- [ ] Download the `workbench-windows` artifact and run
      `signtool verify /pa /v Workbench-*-win64.exe`; expect `Status: Valid` and SignPath Foundation
- [ ] If a signing step complains that it produced no file, the action returned the signed copy at a
      different path: fix the two `Get-ChildItem` steps in the `installer` job (they look in
      `signed-program/` and `signed-installer/`) and run again

**Then nothing changes about releasing**, except that the artefacts are signed:

- [ ] Bump `project(Workbench VERSION …)` in `CMakeLists.txt` when there is something to release
- [ ] Commit, tag `v<version>` matching it exactly, push the tag
- [ ] The `release` job publishes the signed installer and the portable zip, whose `workbench.exe` is
      signed because the signature is applied before `cpack` runs

## Reporting a problem

Open an issue at <https://github.com/GanPB/workbench-3d/issues> if a download fails the verification
above, naming the version and the file.
