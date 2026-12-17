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

Preserve blank lines between logical sections. Do not compress or remove spacing that aids readability.

Use the checkout's DockPipe workflows for check, build, test, package, and
promotion validation. Follow [validation](docs/agents/validation.md). Preserve
unrelated changes. Report the exact checks and native platforms exercised.

For dependent pull or merge requests, use `dorkpipe-pr-stacks` ([the curated stack skill](https://github.com/Dockpipe-Industries/dorkpipe/tree/67efed78ef0daf09a79490d6a5128b757d568257/packages/dorkpipe/resolvers/dorkpipe/assets/skills/dorkpipe-pr-stacks)) to verify the chain, number its layers, and show the final landing branch.

## Parameter wrapping and method documentation

- When a method or function declaration wraps, keep the first parameter on the
  declaration line. Put each remaining parameter on its own line, indented one
  level from the declaration. Follow language syntax and any required formatter.
- Use language-native documentation comments for public methods and functions,
  such as `///` XML comments in C#. Document private helpers the same way when
  callers need to know about a deadline, a side effect, or a failure condition.
  Describe the contract and meaningful parameters, results, cancellation, and
  failure behavior where they affect callers.

## Structured data and JSON

Apply this rule to authored code, tests, fixtures, and build tooling.

- Use typed request, response, and configuration models for structured data.
  Serialize and parse them through the language's standard library or the
  repository's existing codecs.
- In PipeLang, use `json(...) Record` and the generated codecs for stable
  schemas. Use `JsonNode` for genuinely dynamic payloads and the SDK JSON
  writer for dynamic structures.
- Use serializers or codecs to produce JSON. Compare decoded values in tests.
  Never assemble JSON through string concatenation, interpolation, or
  handwritten escaping outside intentional raw test fixtures.
- Tests may use or generate raw JSON when they deliberately exercise malformed
  input, exact wire bytes, protocol framing, or a size or streaming limit.
  Document the property or threshold under test and why the fixture needs
  control of the raw input.

## External Code Reviews

- Always create pull requests in draft mode.
- Never mark a pull request as ready for review.
- Never trigger CodeRabbit reviews or re-reviews.
- Address existing CodeRabbit findings when instructed.
- Only a human may authorize an external review.
