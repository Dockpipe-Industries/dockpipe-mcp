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
    build = Path(os.environ["DOCKPIPE_MCP_BUILD_DIR"])
    if not build.is_absolute():
        raise ValueError("DOCKPIPE_MCP_BUILD_DIR must identify the absolute Release build directory")
    receipt = build / "dockpipe-mcp-descriptor-contract-Release.path"
    descriptor_contract = Path(receipt.read_text(encoding="utf-8").rstrip("\n"))
    if not descriptor_contract.is_absolute() or not descriptor_contract.is_file():
        raise ValueError("Build the MCP descriptor contract before running acceptance")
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
        verify_inventory(fixture, root / "inventory", runtime, archive, descriptor_contract)


if __name__ == "__main__":
    main()
