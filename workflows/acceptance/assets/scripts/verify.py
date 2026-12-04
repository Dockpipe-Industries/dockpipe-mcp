"""Run the standalone MCP wire contract against the DockPipe REST service."""

import contextlib
import os
from pathlib import Path
import tempfile

import adapter_contract as fixture
from inventory_contract import verify_inventory
from modern_contract import verify_modern


def absolute_input(name):
    path = Path(os.environ[name])
    if not path.is_absolute() or not path.is_file():
        raise ValueError(f"{name} must identify an existing absolute path")
    return path.resolve(strict=True)


def main():
    runtime = absolute_input("DOCKPIPE_MCP_RUNTIME_BIN")
    host = absolute_input("DOCKPIPE_MCP_HOST_BIN")
    archive = absolute_input("DOCKPIPE_MCP_WORKFLOW_ARCHIVE")
    chromium = None
    if os.environ.get("DOCKPIPE_MCP_TEST_CHROMIUM"):
        chromium = absolute_input("DOCKPIPE_MCP_TEST_CHROMIUM")

    with tempfile.TemporaryDirectory(prefix="dockpipe-mcp-rest-acceptance-") as temporary:
        root = Path(temporary)
        os.environ["XDG_STATE_HOME"] = str(root / "state")
        browser = fixture.browser_fixture_page() if chromium else contextlib.nullcontext()
        with browser as page:
            fixture.run(str(runtime), str(host), root, str(chromium) if chromium else None, page, False)
        verify_modern(fixture, root / "modern", runtime, host)
        verify_inventory(fixture, root / "inventory", runtime, archive)


if __name__ == "__main__":
    main()
