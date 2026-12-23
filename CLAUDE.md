# Rules for sessions working on this repository

## Versions and releases (ADR-0200)

- A pull request that adds a feature (a roadmap step is one) raises the version in the same pull request: `project(VERSION)` in `CMakeLists.txt` and `version-string` in `vcpkg.json`, the second number up, the third back to 0.
- Documents, proposals, tests, CI and fixes do not raise it. A fix that must go out before the next feature raises the third number.
- Merging it into `main` tags the commit and creates the GitHub release (`.github/workflows/release.yml`). Never push a version tag by hand. After the merge, check that the release was created.
