# DockPipe MCP

This repository owns the standalone MCP host and protocol translation. Begin
with [the task routing index](docs/agents/index.yaml) and read only the guidance
applicable to the change. Read [architecture](docs/agents/architecture.md)
before changing a boundary or a published contract.

DockPipe owns REST authorization, approvals, targets, execution, supervision,
and run and workflow records. Keep MCP tool discovery, schemas, transport, and
response mapping at the adapter boundary. Reuse the versioned REST SDK for
runtime calls. An ID identifies a resource and confers no access.

## How the repositories fit together

- PipeLang owns language semantics, checked documentation, generated codecs,
  the standard library, package manager and independently published SDK.
- PipeServe owns HTTP framing, bounded request and response streaming, TLS,
  peer verification and transport cancellation. Its host calls an injected
  application. PipeServe.Client supplies outbound HTTP to SDK consumers.
- DockPipe owns the versioned REST contract and client, capability discovery,
  caller authorization, approvals, targets, execution and run records.
- DockPipe MCP translates MCP discovery, schemas, sessions and tool calls to
  that REST client. Forward the caller credential and remaining deadline.
  A verified transport peer or resource ID alone never grants access.

Use installed, versioned inputs and verify their declared checksums. Keep
DockPipe workflow orchestration separate from SDK bootstrap. Never locate
dependencies through neighboring checkouts, implicit PATH fallbacks or
vendored copies. When a capability is missing, check the owner's stories
and open PRs, document any uncovered gap there and fix it upstream. Consume
the qualified dependency without duplicating its behavior locally.

## PipeLang source and review standards

Write application code, tools, fixtures and tests in PipeLang. Keep one
substantial type per file. Use descriptive names and one statement per line.
Never minify authored code. Give each control-flow body its own indented lines.
Separate validation, setup, execution and result handling with blank lines.
Keep the happy path easy to follow and handle expected failures at the owning
boundary. Preserve distinct success, cancellation and failure outcomes.
Review the final diff for compressed expressions and lost spacing.

Use checked PipeLang interpolation for paths, URLs, diagnostics and other
text with dynamic values, for example `"${work}/provider-inputs"`. Review
the surrounding function for other split strings when changing it. Keep
command arguments separate. Use typed codecs for structured data since
interpolation does not escape JSON, HTML or shell syntax.

When a declaration wraps, keep the first parameter on the declaration line.
Put each remaining parameter on its own line, indented one level. Follow the
language syntax and any required formatter.

Put checked `///` XML documentation immediately above each public PipeLang
type, method and function. Start with `<summary>` and describe the caller's
contract. Document parameters, return values, resource ownership, deadlines,
cancellation and failures where relevant. Keep parameter names synchronized
with the declaration. Document private helpers when their effects or lifetime
rules are easy to miss. Compile the affected project with the pinned SDK and
resolve documentation diagnostics. Ordinary line comments explain local
decisions and do not replace checked API documentation.

CI accepts PipeLang source, documentation, data and workflow configuration.
Never hide implementation code in configuration, generated strings or data.
During migration, `.github/legacy-sources.txt` pins the exact Git entries of
the remaining compatibility files. Remove each entry with its file once
replacement coverage passes. Keep the inventory empty when the final entry
is removed. CI compares it with the first parent's inventory and rejects new
or changed exceptions.
The filename and identity check cannot judge readability or XML accuracy.
Check both in review. Switch to the shared PipeLang-only language check used
by PipeLang Packages when the last compatibility file is gone.

## Validation and workflow

Place workflow scripts under their owning workflow. Keep temporary artifacts
in ignored `.agents/` storage. Preserve unrelated work.

Use the checkout's DockPipe workflows for check, build, test, package, and
promotion validation. Follow [validation](docs/agents/validation.md). Preserve
unrelated changes. Report the exact checks and native platforms exercised.

For dependent pull or merge requests, use `dorkpipe-pr-stacks` ([the curated stack skill](https://github.com/Dockpipe-Industries/dorkpipe/tree/67efed78ef0daf09a79490d6a5128b757d568257/packages/dorkpipe/resolvers/dorkpipe/assets/skills/dorkpipe-pr-stacks)) to verify the chain, number its layers, and show the final landing branch.

## External Code Reviews

- Always create pull requests in draft mode.
- Never mark a pull request as ready for review.
- Never trigger CodeRabbit reviews or re-reviews.
- Address existing CodeRabbit findings when instructed.
- Only a human may authorize an external review.
