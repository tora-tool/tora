# Releasing TOra

How a release of TOra is made. It is written for the maintainers; users
find what they need in [README.md](README.md).

A release is a tag `v<version>` on branch `tora4` and a GitHub release of
that tag with these files:

| File | Built by | Signed |
|---|---|---|
| `TOra-<version>-windows-x64.msi`, `-user.msi`, `.zip` | GitHub Actions, from the tag | by SignPath, in the workflow |
| `TOra-<version>-windows-x64-symbols.zip` (debug symbols, `.pdb`) | GitHub Actions, from the tag | no |
| `TOra-<version>-macos-arm64.zip` | GitHub Actions, from the tag | on a maintainer's Mac, after the build |
| `tora_<version>-1_<system>_amd64.deb` (Ubuntu 24.04 and 26.04, Debian 13 and sid) | a maintainer, locally | no |
| `tora-<version>.fc44.x86_64.rpm`, `.fc45.` (Fedora 44 and 45) | a maintainer, locally | no |
| `SHA256SUMS` | a maintainer, over the files above | no |

## 1. Before the tag

- The version is `TORA_VERSION_SUFFIX` in [CMakeLists.txt](CMakeLists.txt),
  with the same version in `debian/changelog` (`~alpha.N`, `~beta.N`,
  `~rc.N`) and in [rpm/tora.spec](rpm/tora.spec).
- `ctest` passes, and the smoke test (`tora --smoke-test`, see step 6)
  passes against Oracle, MySQL, MariaDB and PostgreSQL.
- The source builds with the Qt and the compilers of the release files,
  which are older than a development machine's. Both are done on the
  commit that will be tagged, pushed to `tora4` or a `ci-*` branch:
  - the Ubuntu 24.04 package is built (`utils/linux/packages.sh ...
    ubuntu24.04`, step 5): it has the oldest Qt TOra asks for;
  - one run of the workflow started by hand builds Windows and macOS
    (`gh workflow run build.yml -R tora-tool/tora --ref <branch> -f
    platforms=all`): a push to a branch builds Linux only.
  The tag is made when both are through.
- `CHANGELOG.md` says, under the version and date, what someone coming
  from the last published release will notice. It is written release to
  release, not fix by fix:
  - a defect inherited from TOra 3.x: an entry when it matters, marked
    long-standing;
  - a defect of an earlier published release: an entry when a user could
    see it;
  - a defect made and fixed since the last release, refactoring and test
    corrections: no entry (git history holds them, with their tests);
  - corrections are reported by area, not one by one. A correction has
    a line of its own only when the defect stored or lost data, gave a
    wrong result, or ended or froze TOra in a published release. The
    rest of an area is one line ("Data tab: minor bug fixes");
  - a known problem that is not fixed: under "Known issues", in two
    groups: new or worse since the last release, and also in it.
  Consolidate the "Unreleased" section before the tag.
- The release notes are written, from the changelog, and are shorter
  than it: what is new, what changed, the corrections by area, and at
  most twelve known issues, those that can store or lose data in
  ordinary use or end or freeze TOra, in one or two lines each. One line
  links to the full list in `CHANGELOG.md` on the branch.

## 2. Tag

Push the tag to `tora-tool/tora`. The workflow
[`.github/workflows/build.yml`](.github/workflows/build.yml) builds
Windows and macOS for a tag.

## 3. Windows: built and signed by the workflow

The Windows job builds TOra and both installers, hands `tora.exe`,
`trotl.dll` and `libporacle.dll` (in the folder and inside both
installers) and the installers themselves to
[SignPath](https://about.signpath.io), checks that exactly those files came
back signed and every other file unchanged, and makes the zip from the
signed folder. The packages hold no debug files; the `.pdb` files of the
three binaries go into `TOra-<version>-windows-x64-symbols.zip`. The job
`windows-release` attaches the four files to the tag's release, or makes a
draft release if there is none yet.

- What is signed is described by the artifact configuration
  `windows-release` in SignPath; its copy is
  [`utils/windows/signpath-artifact-configuration.xml`](utils/windows/signpath-artifact-configuration.xml).
- A tag is signed when the repository variables
  `SIGNPATH_ORGANIZATION_ID` and `SIGNPATH_SIGNING_POLICY_SLUG`
  (`release-signing`) are set. The API token is the repository secret
  `SIGNPATH_API_TOKEN`.
- Every signing request waits for an approver in SignPath; the job waits
  up to four hours.
- A tag with `signtest` in its name builds Windows only, signs with the
  policy `test-signing` (a self-signed test certificate) and makes no
  release. Use it to try a change to the signing steps, and delete the tag
  afterwards.

## 4. macOS: built by the workflow, signed on a maintainer's Mac

The macOS job builds `TOra.app`, signs it ad hoc and keeps it as the
artifact `tora-macos-arm64`. It is not what is published. The application
is signed with an Apple Developer ID and notarized by hand, on the Mac
whose login keychain holds the Developer ID key:

- The key stays on that Mac. No Apple signing identity, certificate or
  notary key is stored in GitHub secrets, and the workflow has no signing
  step for macOS.
- `codesign` reads the login keychain, so it runs in the maintainer's
  logged-in desktop session (Terminal), not over a plain `ssh` login.
- The notary service is asked with an App Store Connect API key, a `.p8`
  file with a key id and an issuer id. `notarytool` reads no keychain for
  it, so notarizing also runs over `ssh`.

Once on that Mac, put the key file where only the maintainer can read it
and name it in `~/.config/tora/notary.env` (mode 600, one `NAME=value` a
line; [utils/mac/notarize.sh](utils/mac/notarize.sh) reads it, and the
environment before it):

```
TORA_NOTARY_KEY=<full path of AuthKey_<id>.p8>
TORA_NOTARY_KEY_ID=<key id>
TORA_NOTARY_ISSUER=<issuer id>
```

Neither file, nor either id, goes into the repository or into GitHub.

For each release:

```sh
# 1. The application the workflow built from the tag
gh run download <run-id> -R tora-tool/tora -n tora-macos-arm64 -D mac
ditto -x -k mac/TOra.app.zip mac

# 2. Sign: hardened runtime, timestamp, utils/mac/tora.entitlements
security find-identity -v -p codesigning      # shows the identity's name
utils/mac/sign-bundle.sh mac/TOra.app "Developer ID Application: <name> (<TEAMID>)"

# 3. Notarize, staple, and make the release's zip
utils/mac/notarize.sh mac/TOra.app TOra-<version>-macos-arm64.zip

# 4. Check what a user's Mac will say
spctl --assess --type execute -vv mac/TOra.app  # accepted, source=Notarized Developer ID
```

The zip that `notarize.sh` writes holds the stapled application; that file
is the one tested (step 6) and uploaded.

A build made on the Mac itself is signed the same way: configure with
`-DTORA_MAC_SIGN_IDENTITY="Developer ID Application: <name> (<TEAMID>)"`
and `ninja -C build macdeploy` signs with it instead of ad hoc.

Releases up to 4.0.0-alpha.6 carry an ad hoc signed Mac application; their
files are left as they are.

## 5. Linux packages: built locally

From a worktree of the tag, every system at once, each in a podman
container of its own system:

```sh
git worktree add --detach ../tora-release v<version>
utils/linux/packages.sh -a <ANTLR downloads> -o <oracle home> -s ../tora-release -d <out>
```

`<out>/release` then holds the packages under the names of the table above.
Debian's ANTLR is too old for TOra: the C++ runtime 4.13.2 is built from
antlr.org's source zip and linked in, and the downloads are checked against
pinned sums (see [utils/debian/build-deb.sh](utils/debian/build-deb.sh)).
The Oracle home is read for the OCI headers only; nothing of Oracle's goes
into a package. A shared compiler cache makes a rebuild after a small
change quick.

## 6. Test the files that will be published

No release goes out before the actual files have been installed and run on
each platform: both installers and the zip on Windows, the notarized zip on
a Mac, each Linux package in a fresh container of its system
([utils/linux/test-package.sh](utils/linux/test-package.sh) installs one
and runs the smoke test from it; `-i` sets up Instant Client as a user
would). Which file gets the full suites and which the shorter packaging
check is set by the release test rule below, where each release records
what it ran. From the installed copy, not from a build tree, run
the smoke test against Oracle, MySQL, MariaDB and PostgreSQL:

```sh
tora --smoke-test            # Oracle; logins are read from TORA_TEST_*
tora --smoke-test mysql
tora --smoke-test postgres
```

The Oracle suite runs on the current release and on 19c. On Oracle 12.1
run the parts made for it, one at a time (`TORA_SMOKE_ONLY=sessionpages`).

A package whose MySQL driver is linked with MySQL's own client library
(the Ubuntu ones) is also run with MariaDB's library installed beside it:
`test-package.sh -x libmariadb3 PACKAGE mysql` with
`TORA_SMOKE_ONLY=mysqlwork`. TOra uses the library the driver is linked
with, whatever else is installed.

A step whose detail begins with "not tested" names something the file was
not checked for: read each one. Those that name the driver's client
library belong to the Ubuntu packages only (see the known issues).

Also check an upgrade from the previous release's installer or package
(on Windows: the program starts from Program Files afterwards, with every
file of the zip in place; a library that went back a version was once
lost there), the signatures of the Windows files (`Get-AuthenticodeSignature`) and, on
the Mac, a copy unpacked from a downloaded zip, which carries the
quarantine attribute.

On the Mac the smoke test is started from the logged-in desktop session,
with the screen unlocked and nobody at its keyboard or mouse until it
ends: TOra has to stay the front program, and a key or a click from
outside can fail a step or stop the run.

What only a person can judge on the screen is listed in
[docs/HAND-CHECKS.md](docs/HAND-CHECKS.md).

### The release test rule

Every file to be published is installed the way a
user installs it (a fresh container of its system for a Linux package)
and run from the installed copy, never from a build tree. Each one gets
one of two checks:

- **Full suites:** the whole smoke test against Oracle, MySQL, MariaDB and
  PostgreSQL. A package gets them when its Qt version, or a database
  client library it links (libpq, the MariaDB or MySQL client), differs
  from every package already given the full suites in this release. The
  all-users Windows installer and the Mac download always get them.
- **Packaging check:** TOra starts, connects to each database, runs a
  query, exports a result, logs in with a saved password, and is installed
  as an upgrade over the release before. Every other file gets this.

Rotation: a file that got only the packaging check in one release gets
the full suites in the next.

Each release adds its row below: which files got which check, and the
versions that decided it.

| Release | Full suites | Packaging check | Deciding versions |
|---|---|---|---|
| alpha.13 | every file: six Linux packages (MySQL, MariaDB and PostgreSQL in full, Oracle with the debugger steps), both Windows installers and the zip, the Mac download | none (the rule came after) | |
| alpha.16 | before the tag, on files built from the commit two changes earlier: every Linux package on the four databases, the all-users Windows installer on MySQL, MariaDB and PostgreSQL, the Mac application on MySQL, MariaDB and PostgreSQL. After the last change (one to Oracle LOB cells): Oracle from a Linux build, from the all-users Windows installer (19c) and from the Mac application, PostgreSQL from the Windows zip. From the release files: Oracle from the Mac download | every release file: six Linux packages on the four databases and as an upgrade; both Windows installers over the release before and the zip, one or two databases each, all four between them; the Mac download on Oracle and PostgreSQL, and the MySQL work part on MySQL and MariaDB | none: every kind of file had the full suites before the tag |

## 7. Release candidate (betas and 4.0.0)

A beta and the final 4.0.0 are not published straight away: a candidate is
given to the project's other maintainers to try for a few days first.
Alphas skip this step.

- **Beta:** the candidate is the beta itself, kept as a draft release.
  Steps 1 to 6 are done for its tag and the files uploaded to the draft,
  which only maintainers with write access to the repository can see. When
  a few days have passed without a problem that stops it, it is published
  (step 8). A problem found is fixed and released as the next beta number;
  the draft of the faulty one is deleted.
- **4.0.0:** candidates are tagged `v4.0.0-rc.<n>` and published as
  pre-releases, the Debian version `4.0.0~rc.<n>`. When one has gone a few
  days without a problem that stops it, `v4.0.0` is tagged on the same
  commit, its files are built and step 6 is done again on them before they
  are published.

## 8. Publish

```sh
sha256sum TOra-* tora-* tora_* > SHA256SUMS
gh release upload v<version> -R tora-tool/tora <files> SHA256SUMS
```

Add the notes, download the files again and verify them against
`SHA256SUMS`, then publish the release (as a pre-release for alpha, beta
and rc versions).

When a new pre-release is published, delete the release pages of the older
pre-releases, with their files; their tags stay:

```sh
gh release delete v<older version> -R tora-tool/tora --yes   # the tag is kept
```

Only the newest pre-release is offered for download. Final releases (such
as 3.2) are never deleted.

## 9. The website

The site (tora-tool/website, tora-project.org) reads the newest release,
pre-releases included, from GitHub when the page opens, so a release
needs no change there to show its name and files. After publishing:

- open the site and check it names the new release and lists its files;
- if the release adds or changes a feature the site describes, or a new
  kind of package whose file name the page does not recognize, update
  `index.html` in tora-tool/website in the same week.
