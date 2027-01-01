# Public release procedure

A public release includes Authenticode-signed Windows copies of the VPX plugin,
SPIKE 2 runtime and Gadget, plus a separately signed update feed.
Pushing a tag `v<VERSION>` releases the tagged
commit: `.github/workflows/tag.yml` starts the release workflow on `main` with
the tag as its input, which builds, tests, signs and publishes with no manual step.
Whoever may push such a tag can therefore publish an update that every
installed Gadget accepts, so tag creation is restricted (see the one-time setup).

## Before the first public release

- Review the [emulator's dependency register](../runtime/THIRD_PARTY_COMPONENTS.md).
  Confirm that the x86-64 runtime includes only the Dynarmic A32 frontend and no
  retired engine in its link inputs. Review notices, corresponding source
  and remaining distribution rights for the exact candidate.
- Review the public trees, all reachable history, other refs, Actions artifacts,
  releases and repository settings for excluded content. Preserve development
  history privately. Review a single starting commit for each project, then
  record the final plugin and Gadget commits in `release.lock.json` and repeat
  qualification.
- With the reviewed `kiki`, `kiki-vpx-plugin` and `kiki-gadget` checkouts side by side, run
  `python -B tools/check_launch.py` from this project. It checks the initial
  roots, project identities, origins, advertised refs, exact pin, catalog,
  known private paths and shared module headers without
  changing them. This one-commit check applies only to the original
  publication snapshot. It cannot audit file contents, hosting metadata or
  rights.
- For each later reviewed revision, run `python -B tools/check_launch.py --reviewed home=SHA plugin=SHA gadget=SHA` with the full reviewed commit of each checkout. It requires each HEAD to equal its pin, exact origins, clean checkouts, complete history descending from the single reviewed root, a `release.lock.json` in `kiki` naming the `plugin` and `gadget` pins and the same catalog and SDK checks. It reads no remote refs. Never infer pins from default branches.
- Compare the generated website with the configured launch build before
  publishing the site. Run
  `python -B tools/check_launch.py --website build/runtime build/sdk ../kiki-vpx-plugin/build ../kiki-website/index.html`
  from this project after the local build check below. It checks the embedded profile IDs, versions, platform
  filters and scripting example. Review visible copy, guidance and downloads
  separately. This read-only check uses local files and requires no web access.
- Confirm that public source checkouts and pinned dependencies are accessible
  without credentials. Verify a clean build, installation and upgrade on
  Windows with the supported VPX host. Test SPIKE 2 offline, including
  saves, input, video, audio and clean exit.

## Two layers of checks

After a SPIKE 2 profile change, run `python -B tools/public_inventory.py --write-profiles`
and review the generated `systems/spike2/profiles.txt` diff with the profile changes.
Members inherits that exact snapshot. No separate SPIKE 2 list is needed there.

The checks in this repository compare what a release contains with an approved
public inventory: the launch profiles and their pairs in the SDK, the runtime's
CPU frontend, library name and exported host API, the public cache keys (through
`cmake/PublicCacheGuard.cmake`), the structure of the source tree, and the game
families, libraries and interfaces a Gadget executable may name
(`tools/public_inventory.py`). They accept only what is listed and need no
private input, so public CI runs them on every release.

A separate pre-publication review, kept outside this repository, scans the
proposed sources, their complete history and the built artifacts before anything
is made public.

## Changing the SDK check

Every SDK carries `cmake/KikiSdk.cmake`, but no host or tool lets an SDK decide its own validity: each compares that file, with CRs removed, against a trusted copy before it runs it. Kiki's tools and the release workflow use `runtime/cmake/KikiSdk.cmake` of this checkout (the workflow passes it to both hosts as `KIKI_TRUSTED_SDK_CHECK`), the members build uses the locked Kiki checkout, and a public host built alone uses the SHA-256 it pins: `cmake/KikiSdk.sha256` in `kiki-vpx-plugin` and `src/modules/runtime/engine/KikiSdk.sha256` in `kiki-gadget`. `check_launch.py` and the release and members tests refuse pins that differ from the checker. A change to the checker therefore lands in this order:

1. the checker in `kiki`;
2. the new digest in both hosts (`sha256` of the file with CRs removed), each pointing at that `kiki` commit's checker;
3. `release.lock.json` here and the `kiki`, `kiki-vpx-plugin` and `kiki-gadget` pins of the members lock, naming those commits.

## Check an existing Windows build locally

Use clean official `kiki` and `kiki-vpx-plugin` checkouts side by side. The plugin does not pin `kiki`; `PROJECT_HOME` passes the runtime revision of the `kiki` HEAD (the newest commit that changed a runtime input, printed by `tools/runtime_revision.py`; the SDK and the runtime's embedded identity name it) to the plugin build as the approved engine revision, and configure rejects an SDK staged from any other with the check the SDK carries (`cmake/KikiSdk.cmake`, described in `runtime/README.md`). `tools/compose_bundle.py` and the release tools run the same file. In MinGW UCRT64 with Ninja, build the candidate SDK, build the plugin against it and compose the payload the check reads. Run these commands from the parent of both checkouts.

```bash
bash kiki/build.sh
PROJECT_HOME=$(python -B kiki/tools/runtime_revision.py --repo kiki) bash kiki-vpx-plugin/build.sh --sdk "$PWD/kiki/build/sdk"
(cd kiki-vpx-plugin && python -B tools/compose_bundle.py build ../kiki/build/sdk build/payload windows-mingw-x64)
```

From `kiki`, with Python 3.11 or later and the compiler on PATH, run

```powershell
python -B -m unittest discover -s tests -p "test_*.py"
python -B tools/candidate.py --check-local
```

The second command packages the existing builds in a temporary directory,
verifies both DLLs, relinks them with the staged FFmpeg libraries, loads
the relinked pair and removes the temporary packages. It does not install
anything or use a release service.

## One-time setup before the first tag

The owner does these steps by hand. Nothing here is automated, and no key is
ever committed or generated by CI.

On the organisation's current free plan the GitHub API refuses rulesets for a
private repository ("Upgrade to GitHub Pro or make this repository public"). Do
steps 3 to 6 right after `kiki` is made public and before the first public tag;
no release tag may be pushed to the public repository until all six are in
place. A rehearsal in the private repository is described further down.

1. **Signing key pair.** On a trusted Windows machine, build
   `KikiUpdatePublisher.exe` from Gadget (`cmake -S tools/publisher -B signer-build -DKIKI_HOST_ABI=N`
   with `N` from `python -B tools/release.py host-abi` in `kiki`, then `cmake --build signer-build`)
   and run `KikiUpdatePublisher.exe keygen PUBLIC.bcrypt PRIVATE.bcrypt` outside any
   repository. Write the public key as hexadecimal into
   `kiki-gadget/src/modules/updates/security/PublisherPublicKey.txt`, for example
   `-join ([IO.File]::ReadAllBytes("PUBLIC.bcrypt") | ForEach-Object { $_.ToString("x2") })`
   in PowerShell, commit it
   and update `kiki-gadget` in `release.lock.json` before the first tag: every
   installed Gadget trusts only the key it was built with, so a key change after
   the first release needs an update signed with the old key.
2. **Offline backup.** Keep `PRIVATE.bcrypt` on offline media. Write down where,
   and how to replace the key: a leaked key cannot be revoked in installed copies
   except by an update signed with it.
3. **Environment.** In the `kiki` repository settings, create the environment
   `release`. Under deployment branches and tags choose selected branches and
   tags and add exactly one rule: the branch `main`. No tag and no other branch
   may deploy: the release runs on `main` (started by the tag push), and a run of
   another branch, whose workflow file anyone with write access could change,
   never reaches the key. Add no required reviewers (decision D12).
4. **Secret.** Add the environment secret `KIKI_UPDATE_SIGNING_KEY` to `release`,
   holding the base64 encoding of `PRIVATE.bcrypt`, for example
   `[Convert]::ToBase64String([IO.File]::ReadAllBytes("PRIVATE.bcrypt"))` in
   PowerShell. Do not store it as a repository secret of the public repository. Then delete any
   plaintext copy outside the offline backup.
5. **Tag ruleset.** Add a repository ruleset with target tags, enforcement status
   **Active**, target pattern `v*`, and the rules *Restrict creations*, *Restrict
   updates* and *Restrict deletions*. The bypass list holds only the owner, or a
   team whose only member is the owner. Keep `main` protected as well: the workflow
   refuses tags whose commit is not on `main`.
6. **Windows code signing.** Use the existing `release` environment. Its variables
   are `AZURE_CLIENT_ID`, `AZURE_TENANT_ID`, `AZURE_SUBSCRIPTION_ID`,
   `AZURE_SIGNING_ACCOUNT_NAME`, `AZURE_SIGNING_PROFILE_NAME` and
   `AZURE_SIGNING_ENDPOINT` (regional HTTPS URL under `codesigning.azure.net`).
   The release identity holds the **Artifact Signing Certificate Profile Signer**
   role at the **signing account** scope (`AZURE_SIGNING_ACCOUNT_NAME`).
   This assignment covers all certificate profiles in that account.
   `AZURE_SIGNING_PROFILE_NAME` selects the profile the workflow uses.
   Changing that variable does not narrow the identity's Azure permissions.
   Use
   [Azure OIDC federation](https://github.com/Azure/artifact-signing-action/blob/c7ab2a863ab5f9a846ddb8265964877ef296ee82/docs/OIDC.md)
   with issuer `https://token.actions.githubusercontent.com`, audience
   `api://AzureADTokenExchange` and the exact subject GitHub issues for this
   repository and environment. For the name-based format that is
   `repo:Kiki-pinball/kiki:environment:release`. Confirm the configured subject
   format before rollout. No Azure password or exported signing key is used.

The main-only branch rule has no required reviewers. Environment-based federation
alone does not bind a token to a specific job, workflow, tag or reviewed binary.
Other eligible workflow code on main could request OIDC or access the feed key.
Protect main, workflow changes, tag creation, locked inputs and cache writers.
The job validates Windows trust and timestamps and binds the resulting hashes to
the Azure action invocation. The six variables supply no independent publisher
certificate pin. Review the publisher identity and Azure signing logs during
qualification. Independent approval or a narrower federation policy requires
controls outside this repository. An issued signature survives a failed release.

## Release a version

Keep the same SemVer ordering as installed clients. After `1.0.0-alpha8`,
`1.0.0-alpha9` sorts correctly. Use a dotted sequence such as `1.0.0-beta.1`
for the next series. For additional alphas after alpha9, use `alpha9.1`,
`alpha9.2` and so on. Both `alpha10` and `alpha.10` sort below `alpha9`
and would strand existing clients.

1. In `kiki-gadget`, set `VERSION` and the `gadget` section of
   `release-notes/latest.json` for the new version. The `gadget.version` field must
   equal `VERSION`; the `gadget.plain` lines, joined by spaces, become the signed
   feed summary and the What's new section of the release notes (at most 2000 bytes).
2. With the reviewed plugin and Gadget commits checked out and pushed, run
   `python -B tools/release_lock.py --record` in `kiki`. This records the two
   sibling HEADs in `release.lock.json`. Review the diff and keep
   `minimum_gadget_version` at the oldest Gadget that can install the package.
   It may not be newer than `VERSION`. Merge the snapshot to `main`.
3. Check the commit you are about to tag, and the release workflow on `main`: the
   run uses `main`'s `.github/workflows/release.yml` as it is when the tag is pushed,
   and the tagged commit supplies the build and publication tools, including
   code used with the feed key. The OIDC job runs no checkout code.
   Then tag that commit of `main` with `v`
   followed by the Gadget version, for example `git tag -a v1.0.0 -m "Kiki 1.0.0"`,
   and push the tag.

The release run reads and writes the caches of `main`: the toolchain packages, the
compiler cache (with FFmpeg's kept configure result, installed libraries and
assembled objects), the plugin's dependency archives and the staged runtime SDK. The
SDK is kept per runtime revision, under a key made of that revision, the trees of the
runtime inputs, the build settings of the environment, every installed MSYS2 package,
the build folders and the combined digest of `release.yml` and
`windows-build.yml` as `main` has them
(`tools/runtime_revision.py --key`). A release whose runtime inputs did not change
since an earlier release takes that SDK and its build tree instead of building and
testing the runtime again; the plugin, Gadget and candidate checks run on it as on a
fresh one. These caches are an input of the release build that every release run on
`main` can write. The signer job restores none. To build a release without them,
delete the repository's caches before tagging (`gh cache delete --all`).

The tag name is `v<VERSION>` exactly, where `VERSION` is `kiki-gadget/VERSION` at
the locked Gadget commit. Any other tag fails in the first minutes, before
anything is built.

`VERSION` follows Semantic Versioning without build metadata: numbers separated
by dots, then optionally `-` and a pre-release such as `alpha1` or `rc.1`, at
most 32 characters in all. A pre-release is older than its release
(`1.0.0-alpha1` < `1.0.0-alpha2` < `1.0.0`). Two to four numbers are allowed, so
`0.294` stays valid; no number exceeds 65535. A pre-release is published like any other release and
becomes the latest one, which is where installed Gadgets read the feed.

## Windows signing rehearsal without publication

`signing-rehearsal.yml` is a separate, manually dispatched workflow on public
`Kiki-pinball/kiki` main. The default run issues **real Azure signatures**.
Use it only with release-owner authorization. It creates no tag or release,
never builds the feed publisher and has no path to the feed key or a
repository write token. A real release still requires the existing tag gates.

To check artifact replacement and readback in isolation, select `report_only`
when starting the workflow. After the same operator and main checks, this
uploads a small placeholder and replaces it through the normal report job.
It skips all Windows builds, signing and package verification. A green report
check confirms only the artifact round trip. Its JSON records
`report_only: true` and `verified: false`.

The repository variable `KIKI_SIGNING_REHEARSAL_ACTOR_ID` must contain the
authorized operator's positive decimal GitHub account ID. The initial gate
checks it before checkout, outside the release environment. Missing, malformed
or mismatched IDs fail closed. Reruns are disabled. A new authorized dispatch
is required after a failure. The gate requires the dispatch SHA to equal the
current main tip, and qualification checks main again after the build.
The shared workflows restrict each mode to its own caller on main. These checks
depend on trusted main and repository settings. They add no independent
reviewer or Azure authorization boundary.

1. The shared `windows-build.yml` uses the same locked sources, toolchain,
   SDK, Windows builds, tests and unsigned package checks. Rehearsals read
   the release build's main-branch compiler cache, signature-checked toolchain
   packages and digest-checked dependency archives. They never save caches
   or restore a staged SDK. They build and test the runtime each time and
   can still take a full build on a cache miss. Their separate workflow run
   number can overlap a production number. The inventory and dependency
   archive carry `rehearsal: true`, which production `prepare` rejects.
   Gadget runs in standalone mode with the optional Shared Library host
   disabled. The caller passes no secrets, including Google registration
   and private checkout keys. The locked hosts must be publicly readable.
2. The only temporary Actions artifact, `signing-rehearsal`, contains
   `unsigned/` and `to-sign/` from this run. The checkout-free Windows job in
   `windows-sign.yml` receives only `id-token: write` in `release`. It moves
   just `to-sign/` into the signing workspace, leaves the validation packages
   unopened and checks the same three names, original hashes, Azure profile,
   signatures and timestamps as production.
3. The signer returns the three signed digests, PE checksums, certificate tables
   and certificate fingerprints as job outputs. No signed binary is uploaded.
   A certificate table over 24,000 bytes fails the rehearsal. The verification
   job reconstructs each image, matches the signer's SHA-256, and runs
   `candidate.finalize` in temporary storage. This repeats Windows trust,
   package, source, relink and inventory checks. No candidate is promoted.
4. After an accepted gate, the report job runs even on failure. It overwrites
   the handoff with `report.json` under the same artifact name, downloads the
   remaining run artifacts and requires exactly that file with identical bytes.
   The pinned download action extracts one artifact directly into `retained/`.
   Multiple artifacts produce subdirectories and fail the check.
   The report lasts 14 days. A failed verification records failure and fails the
   job. If cancellation, runner loss or a service failure prevents replacement,
   the original handoff has a one-day retention setting. Check the run for
   leftovers after an interrupted rehearsal.

Treat temporary artifacts, job outputs and logs as public. A party with the
unsigned files and certificate data could reconstruct signed copies. Replacing
an artifact cannot revoke signatures or recall previous downloads. Inspect the
report's source pins, per-file hashes and certificate fingerprints against the
expected publisher and Azure signing history. The rehearsal does not qualify
the optional Google integration, signed feed, GitHub promotion or client updates.

## Rehearse while the repositories are private

A tag pushed while `Kiki-pinball/kiki` is private runs the same workflow and
publishes a release that only people with access to the repository can read.
The same Windows signature checks are required. A rehearsal also issues real
signatures, so use only an authorised profile. Two things differ:

- The plugin and Gadget checkouts need read access. Add a read-only deploy key
  to `kiki-gadget` and to `kiki-vpx-plugin` and store the private halves as the
  repository secrets `KIKI_GADGET_READ_KEY` and `KIKI_VPX_PLUGIN_READ_KEY` of
  `kiki`. Only the checkout steps read them.
- `tools/release.py` asks GitHub whether `kiki` is private, in `prepare` and
  again in `finish` immediately before publishing. While it is, the check that
  every source revision can be read without credentials is skipped.

The `release` environment of a private repository cannot hold secrets or rules
on every GitHub plan. The publish job then reads `KIKI_UPDATE_SIGNING_KEY` from
a repository secret of the same name. Everyone with write access to the
repository can read a repository secret through a workflow, and a copied key
cannot be revoked in installed Gadgets. Rehearse with a disposable key pair
whose public half is committed in the rehearsal Gadget, or keep write access to
the owner alone for as long as the real key is stored this way.

### Smoke-test a private release in Windows Sandbox

Use a fresh folder for each tag. On the signed-in host, set `$tag` to the
approved rehearsal tag and download just the three test files with PowerShell.

```powershell
$folder = Join-Path $env:TEMP ("kiki-smoke-" + [guid]::NewGuid())
$assets = @("kiki-gadget.exe",
            "kiki-vpx-plugin-$tag-windows-x64.zip", "kiki-stable-feed.json")
$repo = "Kiki-pinball/kiki"
$release = gh api "repos/$repo/releases/tags/$tag" | ConvertFrom-Json
if ($LASTEXITCODE -or $release.tag_name -cne $tag) { throw "Cannot read tag" }
New-Item -ItemType Directory -Path $folder -ErrorAction Stop
foreach ($name in $assets) {
    $item = @($release.assets | Where-Object { $_.name -ceq $name })
    if ($item.Count -ne 1) { throw "Expected one $name" }
    gh release download $tag --repo $repo --dir $folder --pattern $name
    if ($LASTEXITCODE) { throw "Download failed for $name" }
    $hash = Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $folder $name)
    if ("sha256:$($hash.Hash)" -ne $item[0].digest) { throw "Digest mismatch for $name" }
}
```

Map only the verified folder read-only. Keep GitHub credentials on the host.
Copy the files into a writable guest folder. Run Gadget alone first and check
**Open Library** with no runtime. Select a compatible VPX 10.9 installation.
Test Run ROM and an included plugin install with networking disabled.
In **Installations**, choose **Install plugin from ZIP** with only the ZIP.
Check that a mismatched runtime fails before any installation,
then install the matching pair and verify Ready. A private repository cannot exercise anonymous GitHub downloads.
Repeat Guided Setup with just the EXE and test both updaters after publication.

Before the repositories become public: let every rehearsal run finish or cancel
it, then delete the rehearsal releases, tags and workflow runs, both read keys
with their deploy keys, and the repository copy of the signing key. Then set up
the environment as described under one-time setup. From then on the checkouts
read the public repositories and the source check runs.

## What the workflow does

`.github/workflows/tag.yml` answers the tag push with one job on Linux that holds
only `actions: write`: it checks the forms of the tag and of the commit the push
made it name (`github.sha`, the commit also for an annotated tag) and starts
`.github/workflows/release.yml` on `main` with both as inputs (`gh workflow run`,
with the run's own token; `workflow_dispatch` is one of the two events such a token
may start). A run of the tag itself could save caches only for that tag, where no
later release finds them.

`release.yml` can also be started by hand on `main` with an existing tag, for
example to retry a release whose run failed: name the tag and the commit the original
push named (the `commit` input is required, so a tag moved meanwhile is refused). Only
tags on commits with `tools/runtime_revision.py`, `tools/authenticode.py` and
`tools/verify_authenticode.ps1` can enter the signing workflow. The first
identifies the runtime inputs. The other two verify signed images and Windows
trust. The gate checks presence only, before any tagged scripts can run.
It releases only what the push of that tag would have released. Its first job,
**gate** (Linux, `contents: read`, no secret), runs only git in the workflow's own
lines on a checkout of `main`: it peels the tag to its commit, refuses it when it
names another commit than the `commit` input, requires the commit to be an ancestor
of `main`, and uploads the tag and commit as the artifact `release-gate`. Later
source checkouts use that commit, never the tag name, so no code of the tag runs
before this check. The tagged tree's `check-tag` repeats it and compares the tag
with `v<VERSION>`, and the publish job refuses a tag that moved and a published
release. Runs of the same tag queue one behind the other; the earlier one fails at
publication if the tag was moved meanwhile. A tag on a commit that is not on `main`
fails in the gate, before anything is built.

The input `rebuild` builds and tests the runtime even when an SDK of its runtime
revision is stored, and stores nothing. A run that reuses a stored SDK checks it
against the record its building run wrote (`build/runtime-record.json`: run, commit,
key inputs, the SHA-256 of `kiki_runtime.dll` and of the SDK inventory, the runtime
test summary) and prints it; the candidate record (`runtime_run`) and the release
notes say which run built and tested the runtime.

After the gate, the Windows build and feed signer run independently. Optional
Linux and macOS jobs still depend on a successful Windows build.

**candidate** (`contents: read`, no signing key). It reads `release.lock.json`,
checks out the locked plugin and Gadget, and runs `tools/release.py check-tag`: the
tag must point at the checked-out commit, that commit must be on `main`, and the tag
must equal `v<VERSION>`. It then builds and stages the SDK from this commit, or
takes the one kept for its runtime revision, configures both hosts with that
runtime revision as `expected_sdk_revision`, builds and tests the plugin, and
builds Gadget. `tools/candidate.py` verifies the unsigned
build including both relocated relink kits and the reproducibly stripped
runtime. Its intermediate `unsigned/build.json` inventory and validation ZIPs travel in
`windows-unsigned`. After the tests and a remote tag and version check,
`--stage-signing` copies just the three checked images into `windows-to-sign`.
The inventory digest and individual input SHA-256 values pass as job outputs.
This job also uses the repository secret `KIKI_GOOGLE_CLIENT_JSON` for Gadget's
Desktop registration, never the signing key.

**signer** (`contents: read`, no signing key; its only secret is the Gadget read
key of a rehearsal, used by the checkout step alone). It runs the release tools'
own tests (`tests/`), then checks out the locked Gadget at
the exact commit, installs the pinned toolchain and builds only
`kiki-gadget/tools/publisher` (the same sources as Gadget's `kiki_update_publisher`
target; the job runs the Gadget test that keeps the two lists equal). It restores
no cache and uses no artifact, so nothing from the candidate build reaches it. It signs and verifies feeds with a disposable key pair (with and without
a predecessor, and rejects a feed under another key), deletes the keys, and uploads
`KikiUpdatePublisher.exe` with its digest as a job output.

**sign_libraries** signs the checked runtime and plugin DLLs. **bundle**
uses a read-only checkout without signing credentials to put the resulting
plugin ZIP into the tested Gadget executable. **sign_windows** signs Gadget
and verifies the three timestamped images. Both signing jobs use the isolated
Windows signing workflow with no checkout or project scripts.

**finalize** (Windows, `contents: read`) verifies both handoffs before packaging.
It reconstructs the embedded ZIP from the signed DLLs and compares the signed\nimages against the expected bytes, allowing only changes
to the PE checksum and certificate directory plus alignment and a terminal
certificate. It rechecks Windows trust. The SDK, build tree, cached outputs,
ANGLE files and relink manifests stay unchanged. It updates the runtime digest
in `kiki/runtime-source.json`, then the DLL and metadata rows in `kiki/SHA256SUMS`,
then builds the final plugin ZIP and runs Gadget's package verifier on it.
It records the original PE evidence in
`Kiki-Dependencies.zip/versions.json` and `candidate.json`. Only then does it
seal the four assets, check the complete candidate again and upload
`windows-candidate` with the inventory digest as a job output.

**publish** (environment `release`, `contents: write`, Windows for CNG, one
repository-wide concurrency group so an older tag cannot overtake a newer one). The
group uses `queue: max`, so every waiting release stays queued instead of GitHub
cancelling all but the newest waiter. GitHub does not guarantee the order of
waiters: an older tag that runs after a newer one fails the version-order check and
leaves at most a draft. A waiter cancelled for any other reason also leaves at most a
draft; rerunning that run completes it. (actionlint 1.7.12 does not know the
documented `queue` key yet and reports it; that report is expected.) It
downloads the final candidate and feed signer and checks them against the digests reported by the jobs
that built them, and checks out the locked Gadget at the exact commit for the public
key. Then, in separate steps:

1. **prepare** (GitHub token, no key): rechecks the candidate, the signed hashes
   from `sign_windows`, embedded signatures and timestamps, the lock and the
   tag-to-version rule; checks on GitHub that the tag, peeled through an annotated
   tag, still names the built commit and that the commit is still on `main`; reads the
   earlier releases (inside the concurrency group) to check that the Gadget
   version is newer than every stable public release and to collect the accepted
   hashes; checks that the source revisions are publicly readable; refuses if a
   published release for the tag exists, otherwise creates a draft for the existing
   tag (`gh release create TAG --verify-tag --draft`) or reuses the draft of an
   earlier attempt and deletes assets that do not belong to it; uploads the binaries
   and checks the tag and `main` once more, so a tag moved during the upload fails
   before the feed is signed.
2. **sign** (key, no GitHub token): writes `KIKI_UPDATE_SIGNING_KEY` to a temporary
   file under the runner's temp folder, runs the signer from the signer job with an
   empty environment to sign `kiki-stable-feed.json` pointing at the uploaded files,
   verifies the feed with the same signer and the public key from the Gadget source,
   and checks its contents. The key file is deleted when the step ends and again by an
   `always()` step.
3. **finish** uploads the compatibility feed and verifies the player draft.
   It uploads the versioned source archive and the same signed feed to
   [Developer files](https://github.com/Kiki-pinball/kiki/releases/tag/developer-files).
   The first run creates that release at the built commit with `make_latest=false`.
   Later runs add files to it, so leave release immutability off for this workflow.
   Once both files are available, the job rechecks the player tag and `main`,
   publishes the player draft by ID and verifies `releases/latest`.

Where the inputs come from:

- plugin and Gadget commits: `release.lock.json` at the tagged commit;
- feed version and revision: `kiki-gadget/VERSION` and the locked Gadget commit;
- summary: `gadget.plain` in `kiki-gadget/release-notes/latest.json`;
- minimum Gadget version: `minimum_gadget_version` in `release.lock.json`;
- accepted installed Gadgets (`from_sha256`): GitHub's SHA-256 digest of the bytes
  currently attached as `kiki-gadget.exe` to every earlier published,
  non-prerelease release. A published release with older Gadget ZIPs but no
  `kiki-gadget.exe` stops the release; plugin-only releases are skipped. The first
  release has none; its feed carries an empty list, which the publisher and Gadget
  accept. Installed Gadgets do not consult this list.

## Reruns and failures

- A failure before publishing may leave a draft. The intermediate Windows
  artifacts expire after one day. If they expire, rerun the whole workflow
  after checking the tag and release state. A new timestamp changes signed
  hashes. Never mix files between runs. A retry reuses the draft and replaces
  its assets and the two developer files for that unpublished version.
  Earlier versions remain available.
- A published release for a tag is final. A rerun, or a moved tag, is refused. Fix
  forward with a new version and tag.
- If the tag itself was wrong, delete the draft and the tag (owner only), correct
  `main` and tag again.

Signed candidate verification requires Windows with PowerShell 7 (`pwsh`)
and a working Windows trust store. Historical unsigned candidates remain
inspectable, but `prepare` requires the signed job output for new releases.
The earlier manual path (`release.py --draft` and `--publish` with an offline key)
is removed. To inspect a finished run's candidate without uploading, run
`python -B tools/release.py verify --run RUN` with an authenticated `gh`. For a run on `main` it takes the commit from that run's `release-gate` artifact (the runs API returns no inputs); for a tag-push run of the earlier workflow, from the run's `head_sha`.

## Review before tagging

Review the content at the selected Gadget revision. Check the notices and
credits for both editions, including the shared achievement catalog. Run
`python -B tools/tests/test_insider_catalog.py` from the Gadget checkout.
Keep player data, private review files and optional third-party artwork
out of the candidate. Check embedded resources as well as ZIP entries.

For a coordinated Table Guidance update, [compare the generated copies](../guidance/README.md#prepare-an-edition)
before delivery. Verify that Gadget on Windows can use its offline copy and that the Linux and macOS
`#convert/startup` link opens the website's configured start topic.
Newer website editions can ship independently of the desktop apps.

The product version comes from Gadget's `VERSION` file and never increments during packaging. Installed Gadgets order public releases by this version: they read the tag `v<VERSION>` of each stable release and take the newest one that carries the Windows application below. The publish step rejects a version that is not above every stable public release. Pre-release identifiers follow Semantic Versioning, so one that contains a letter is ordered as text: `alpha10` sorts below `alpha2`, while `alpha.10` sorts above `alpha.2`.

The public build number is the fixed floor 14 plus the release workflow run number. The floor is a code constant in `tools/desktop.py` and reads no repository setting. A rerun keeps its number. It is compiled into Gadget and shown in the release notes; it no longer appears in a file name.

Install the first Windows x64 release in this format manually once. Builds
through alpha6 expect two older ZIPs and cannot update to this format. Leave published assets intact. Before tagging,
pin the new Gadget revision in `release.lock.json` and verify the tag matches
the new Gadget version.

The release notes lead with the VPX plugin for each available platform.
Gadget and standalone runtimes appear in separate collapsed sections.

- `kiki-vpx-plugin-<tag>-windows-x64.zip` contains the matched plugin and runtime.
- `kiki-gadget.exe` is Gadget for Windows. Run it directly. It includes the matching plugin ZIP and is the update payload.
- `kiki-stable-feed.json` remains on the player release for installed Gadgets.
  Keep publishing this copy until the compatibility period ends.

The collapsed source section links to two versioned assets under `developer-files`.
`kiki-developer-sources-<tag>.zip` is the candidate's `Kiki-Dependencies.zip`,
including Gadget notices, dependency sources and relinking materials.
`kiki-stable-feed-<tag>.json` is the signed feed for that exact release.
Gadget uses the selected public release version to find it and falls back to the
original feed for earlier releases. Custom feed settings are independent.

Here `<tag>` includes the leading `v`. Website links can use
`releases/latest/download/<filename>` for Gadget. Its updater checks the EXE against the GitHub asset digest and uses the signed feed for runtime updates.

### Separate plugin and runtime archives

The publisher uses the signed Windows package and the verified native kits.
It publishes `kiki-runtime-<tag>-<target>.<ext>` for each enabled target and
`kiki-vpx-plugin-<tag>-<target>.<ext>` for each enabled native kit alongside
the existing Windows ZIP. Use `.tar.gz` on Linux and `.zip` on Windows and macOS.
The runtime archive contains the host library in `kiki/`, bundled
graphics libraries, notices and revision information. The plugin archive keeps
the complete `kiki/` folder including its runtime and checksums. No extra
build jobs or changes to the Windows update feed are needed.

### Optional Linux and macOS downloads

Each repository variable enables a build job and three downloads for its target.
Leave it unset until the locked Gadget sources include the platform code,
a compatible SDK and runtime are available, and a clean installation has
passed on that architecture.

| Variable set to `true` | Asset |
| --- | --- |
| `KIKI_LITE_LINUX_X64` | `kiki-gadget-lite-linux-x64.tar.gz` |
| `KIKI_LITE_MACOS_X64` | `kiki-gadget-lite-macos-x64.zip` |
| `KIKI_LITE_MACOS_ARM64` | `kiki-gadget-lite-macos-arm64.zip` |

On public main, dispatch **Public Lite kit rehearsal** from GitHub Actions
(`mac-test.yml`, target `all`). This builds Linux x64 and both Macs in
sequence using read-only public checkouts without deployment keys. The test
archives are available to signed-in GitHub users from the run for 14 days.
They carry the locked Gadget version and are separate from published releases.
Check each archive's BUILD.txt against the tested revisions before sharing it.
This workflow leaves tags, release switches and the update feed untouched.
During a release, both Mac jobs can request a runner as soon as the tag
passes verification. Each architecture runs one Public release job at a
time. Linux still follows the Windows candidate. The Windows job summary
reports compiler cache statistics since this job restored the cache.
The release workflow waits for all enabled targets before publishing the
Windows and enabled Linux and macOS downloads together. A failed enabled job blocks publication.
Both workflows use `tools/build_lite_kit.sh`. Each job
reads both host pins from the selected home commit, builds against one SDK,
tests the archived app and checks the extracted plugin folder with Gadget.
Each Lite kit contains Gadget, the matching plugin and runtime,
notices, build revisions and setup instructions. The publisher checks the
exact archive digest before attaching it. Windows updates remain separate.

The Mac builds are ad hoc signed and unnotarized. Keep this
warning near the Mac links and in the archive. Test the downloaded kit on
each platform, including a clean VPX setup, Run ROM, a configured table,
saved settings after restart and an existing installation. Review source
and license materials for the exact native dependencies before enabling a
target. Keep an untested target off.

### Post-release checks

After publication, verify from a signed-out machine that installed clients
find the release, update in place and keep their settings, and that a second
check reports current. Verify the signed runtime update separately and check a
direct offline launch.
