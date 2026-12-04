# MCP tool contracts

`core-tools.v1.json` defines the fixed MCP tool descriptors and their input and
output schemas. The host combines them with the capability registry published
by the connected Dockpipe runtime. Discovery probes the runtime for optional
command and environment-apply support.

The inventory fixture initializes the installed workflow package and pages
through its advertised tools. It compares each descriptor with the SHA-256 of
the legacy host's descriptor serialized as compact, sorted-key JSON. The
baseline covers the fixture's 129 enabled tools, including optional command
and environment-apply tools. Review schema and description changes alongside
updates to those checksums.
