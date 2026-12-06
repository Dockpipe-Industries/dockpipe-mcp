# DockPipe MCP

This repository owns the standalone MCP host and protocol translation. Begin
with [the task routing index](docs/agents/index.yaml) and read only the guidance
applicable to the change. Read [architecture](docs/agents/architecture.md)
before changing a boundary or a published contract.

DockPipe owns REST authorization, approvals, targets, execution, supervision,
and run and workflow records. Keep MCP tool discovery, schemas, transport, and
response mapping at the adapter boundary. Reuse the versioned REST SDK for
runtime calls. An ID identifies a resource and confers no access.

Use explicit, versioned dependency inputs and verify the declared checksums.
Never use a neighboring checkout as an implicit dependency. Use descriptive
names, ordinary formatting, explicit error and cancellation handling, and
bounded resource use. Keep one responsibility per type and place behavior at
its owning boundary. Place workflow-specific scripts under the owning workflow.
Use ignored `.agents/` for temporary notes, artifacts, and experiments.

Use the checkout's DockPipe workflows for check, build, test, package, and
promotion validation. Follow [validation](docs/agents/validation.md). Preserve
unrelated changes. Report the exact checks and native platforms exercised.

For dependent GitHub pull requests, use `dorkpipe-github-pr-stacks` ([the curated stack skill](https://github.com/Dockpipe-Industries/dorkpipe/tree/39d365159a472764c21a5804e7d2b2312211a6aa/packages/dorkpipe/resolvers/dorkpipe/assets/skills/dorkpipe-github-pr-stacks)) to verify the native stack, number PR titles, and check the landing branch.
