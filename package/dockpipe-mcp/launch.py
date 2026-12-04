"""Launch the packaged MCP host with the workflow's argument vector."""

import json
import os
from pathlib import Path


def main():
    arguments = json.loads(os.environ.get("DOCKPIPE_ARGS_JSON", "[]"))
    if not isinstance(arguments, list) or any(not isinstance(value, str) for value in arguments):
        raise ValueError("MCP host arguments must be an array of strings")

    executable = Path(__file__).resolve().parent / "assets" / "tooling" / "bin" / "dockpipe-mcp"
    os.execv(executable, [str(executable), *arguments])


if __name__ == "__main__":
    main()
