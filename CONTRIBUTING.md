# Contributing to Kiki

You can help by reproducing a problem, correcting a setup step or testing a
change on a different cabinet. Start with the smallest example you can share.

[Install the tools and build the public projects](README.md#build-locally).

## Commit identity across Kiki-pinball

Maintainers use **Kiki Project** as both author and committer for project work
in every Kiki-pinball repository. Outside contributors keep their own identity.
Run these commands in each maintainer checkout before committing.

```sh
git config --local user.name "Kiki Project"
git config --local user.email anon@localhost
git var GIT_AUTHOR_IDENT
git var GIT_COMMITTER_IDENT
```

With Git that supports configured hooks, copy the reviewed
[identity check](tools/check-commit-identity.sh) to a stable location outside
the checkout. In each repository, set the path to that copy and verify the hook.

```sh
git config --local hook.kiki-project-identity.command 'sh "/absolute/path/to/check-commit-identity.sh"'
git config --local hook.kiki-project-identity.event pre-commit
git hook run pre-commit
```

The hook checks new local commits. When applying someone else's work with
their original author, use `git -c kiki.preserveAuthor=true commit --author=...`
for that commit only. The project committer check still applies. Preserve
third-party copyright notices and upstream history.
Use the Kiki-pinball organization for build inputs and release destinations.

## Keep text in UTF-8

Use explicit UTF-8 for source, documentation and generated patches. Preserve
existing line endings and byte order marks. Windows PowerShell 5.1 can read
UTF-8 without a byte order mark using a legacy code page. Specify
`Get-Content -Encoding UTF8` when inspecting text there.

The [encoding check](tools/check_encoding.py) works from the root of any
Kiki repository. Run it without arguments to scan working files, including
untracked files that Git does not ignore. It skips top-level archive folders
whose names begin with an underscore. Review flagged lines against the
original text before editing them.

To check staged content on each commit, copy the reviewed script to a stable
location and configure a separate hook alongside any existing hooks.

```sh
git config --local hook.kiki-encoding.command 'python -B "/absolute/path/to/check_encoding.py" --staged'
git config --local hook.kiki-encoding.event pre-commit
git hook run pre-commit
```

## Report a problem

[Search the shared tracker](https://github.com/Kiki-pinball/kiki/issues) for
the symptom and game. If an open report matches, add the versions you tested
and any new evidence. Otherwise [choose a report type](https://github.com/Kiki-pinball/kiki/issues/new/choose).
Use the same tracker if you are unsure which component is responsible.

A useful report identifies the first step that fails. For example,
“I can open the table in VPX. After I press Start, the score display stays
blank. The same game shows a score when I use Run ROM in Gadget.”

Only include steps you actually tried. Share a short, redacted log excerpt
if it helps. Remove account details, local paths and private links. Keep
keys, tokens, game files, tables and saves out of issues and pull requests.
Avoid posting instructions for exploiting a security problem in a public issue.

## AI use, testing and local builds

If you are outside the **Kiki-pinball GitHub organization**, include these
three items in every new issue and pull request, even when you submit from
an app or the command line. Organization members may enter `Member` instead.

- **AI model and effort** — List each model used to investigate, write or
  implement the submission. Include its version and reasoning effort setting
  as displayed by the tool. If a detail is hidden, say `Not shown`.
- **Testing** — Give the manual steps or automated checks you ran, the
  environment and the result. Mention failures and anything left unverified.
- **Local builds** — Name each component you built, the platform, configuration
  or command and whether the build succeeded.

Write `None` for any item that does not apply. You can report a problem
without using AI, running tests or building locally. Keep prompts, private
conversations and sensitive data out of the report.

### Example from a player

> **AI model and effort** — None
>
> **Testing** — Reopened the table twice in VPX 10.9 on Windows 11. The score display stayed blank both times.
>
> **Local builds** — None

Reviewers should ask for missing details before triage or merge.

## Choose the right repository

| Change | Where to work |
| --- | --- |
| Setup instructions, release packaging or project links | [Kiki](https://github.com/Kiki-pinball/kiki) |
| Table Guidance correction or new example | [Guidance contribution guide](guidance/CONTRIBUTING.md) |
| Table scripts, devices or the VPX interface | [Kiki plugin](https://github.com/Kiki-pinball/kiki-vpx-plugin) |
| Runtime, game profiles or emulation | [Runtime](runtime), [SPIKE Common](systems/spike-common) and [SPIKE 2](systems/spike2) in Kiki |
| Game setup, library or launch tools | [Gadget](https://github.com/Kiki-pinball/kiki-gadget) |

## Submit a change

1. Discuss larger proposals in the shared tracker first. Describe what a player
   or author is trying to do and where they get stuck.
2. Start from the target project's current `main`. Keep one change per pull
   request. Link related changes if more than one repository is involved.
3. Include a small regression test or reproducible manual check. For a guide,
   follow the revised steps from the beginning. For a change shared by both
   apps, check both editions.
4. Describe the result, your test environment and any gaps. Add source, license
   and attribution for material you have permission to redistribute.

For this repository, run the relevant checks from its root with Python 3.

```sh
python -B -m unittest discover -s tests
python -B -m unittest discover -s guidance
```

Edit Table Guidance in [guidance](guidance/README.md). The website and
Gadget copies are generated from that source.
