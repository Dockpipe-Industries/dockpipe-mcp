# Promotion

Review changes into `dev`. Promote the exact qualified candidate from `dev`
to `staging` and from `staging` to `master` through pull requests. Every
promotion runs full qualification. Keep branch deletion and force pushes
disabled and require peer review and the quality gate on protected branches.
Verify promotion source and destination before the required gate can pass.

The CI content scope compares tracked content identities. It may skip the native
suite for docs-only PRs. Toolchain, source, workflow, or dependency-lock changes
require native tests. Missing or ambiguous comparison data requires full tests.
