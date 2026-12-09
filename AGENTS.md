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

For dependent pull or merge requests, use `dorkpipe-pr-stacks` ([the curated stack skill](https://github.com/Dockpipe-Industries/dorkpipe/tree/67efed78ef0daf09a79490d6a5128b757d568257/packages/dorkpipe/resolvers/dorkpipe/assets/skills/dorkpipe-pr-stacks)) to verify the chain, number its layers, and show the final landing branch.

## Parameter wrapping and method documentation

- When a method or function declaration wraps, keep the first parameter on the
  declaration line. Put each remaining parameter on its own line, indented one
  level from the declaration. Follow language syntax and any required formatter.
- Use the language's built-in documentation syntax where available for public
  methods and functions, and for internal ones with behavior callers need to
  understand. Document the contract and any non-obvious parameters, return
  values, failure modes, cancellation, or side effects.
