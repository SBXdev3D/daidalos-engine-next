# ADR-0200: A version and a release for each feature

- **Status:** Accepted
- **Date:** 2026-12-23
- Amends ADR-0038: what starts a release, and drafts.

## Context

The version has been 0.1.0 since the first release workflow (ADR-0038), which waits for a tag pushed by hand. None ever was: no tag, no release, and builds weeks apart that call themselves the same. The owner's rule of 23 December 2026: each new feature merged into `main` raises the version and gets a release on GitHub.

## Decision

- **A pull request that adds a feature raises the version**, in `project(VERSION)` in `CMakeLists.txt` and `version-string` in `vcpkg.json`, in the same pull request: the second number, the third back to 0 (0.1.0, 0.2.0, 0.3.0). A roadmap step is a feature. CI still never writes commits.
- **What is not a feature does not:** proposals and other documents, tests, CI and fixes. A fix goes out with the next feature; one that cannot wait raises the third number.
- **1.0.0 is the owner's to call.**
- **The merge releases.** `release.yml` runs when a push to `main` changes either file, or the workflow. If the version has no tag yet, it builds both archives, tags the merged commit `vX.Y.Z` and creates the release, its notes generated from the pull requests merged since the last one. If it has one, it stops there. No tag is pushed by hand any more.
- **The two files must agree:** `scripts/read_version.py` checks it, on pull requests in `ci.yml` and before a release.
- **Releases are published at once,** no longer drafts to review as in ADR-0038. What held them back is settled: on 23 December 2026 the owner confirmed that the factory's textures are the owner's own and that its free sounds are free for commercial use (`assets/Factory/LICENSE.md`).
- **The rule is in `CLAUDE.md`** too, so that sessions working on the repository follow it.

## Consequences

- Each feature costs a Windows and a Linux shipping build.
- Two branches open at once raise to the same version; the second to merge takes the next one when it is brought up to date.
- A release is public minutes after its merge: what is wrong in it is fixed by the next one, not caught in a draft.
- A release that fails half-way is finished by running the failed jobs again.
- The first merge of this workflow releases 0.1.0 as it is, the base the next notes start from.

## Alternatives considered

- **CI raising the version itself on each merge:** it would have to write to `main`, and guess what is a feature.
- **Tags by hand, as before:** a step to forget, and it was.
- **A release per merge, documents included:** most merges of December 2026 were proposals; their releases would be the same program.
