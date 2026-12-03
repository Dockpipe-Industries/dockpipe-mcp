"""Run the pinned DockPipe contract with the PipeServe host in REST-only mode."""

import contextlib
import hashlib
import importlib
import os
from pathlib import Path
import sys
import tempfile
from urllib.error import HTTPError
from urllib.request import urlopen


def absolute_input(name, directory=False):
    path = Path(os.environ[name])
    if not path.is_absolute() or (directory and not path.is_dir()) or (not directory and not path.is_file()):
        raise ValueError(f"{name} must identify an existing absolute path")
    return path.resolve(strict=True)


def load_contract(directory):
    lock = Path(__file__).with_name("contract.sha256")
    for entry in lock.read_text(encoding="utf-8").splitlines():
        expected, filename = entry.split()
        path = directory / filename
        if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
            raise RuntimeError(f"Contract checksum mismatch for {filename}")
    sys.dont_write_bytecode = True
    sys.path.insert(0, str(directory))
    return importlib.import_module("mcp_transition_contract")


def require_unregistered_mcp(origin):
    try:
        with urlopen(f"{origin}/mcp", timeout=4) as response:
            status = response.status
    except HTTPError as error:
        status = error.code
    if status != 404:
        raise RuntimeError(f"The REST runtime still exposes /mcp (HTTP {status})")


def main():
    directory = absolute_input("DOCKPIPE_MCP_CONTRACT_DIR", directory=True)
    runtime = absolute_input("DOCKPIPE_MCP_RUNTIME_BIN")
    host = absolute_input("DOCKPIPE_MCP_HOST_BIN")
    chromium = None
    if os.environ.get("DOCKPIPE_MCP_TEST_CHROMIUM"):
        chromium = absolute_input("DOCKPIPE_MCP_TEST_CHROMIUM")
    fixture = load_contract(directory)
    from inventory_contract import verify_inventory
    from modern_contract import verify_modern

    original_listener = fixture.listener
    runtime_rest_only = os.environ.get("DOCKPIPE_MCP_REQUIRE_REST_ONLY_RUNTIME") == "1"

    @contextlib.contextmanager
    def rest_only_listener(root, environment, name, command, scheme):
        if name == "pipeserve" or (name == "dockpipe" and runtime_rest_only):
            command = [*command, "--rest-only"]
        with original_listener(root, environment, name, command, scheme) as address:
            if name == "dockpipe" and runtime_rest_only:
                require_unregistered_mcp(address[0])
            yield address

    fixture.listener = rest_only_listener
    with tempfile.TemporaryDirectory(prefix="dockpipe-mcp-rest-acceptance-") as temporary:
        root = Path(temporary)
        os.environ["XDG_STATE_HOME"] = str(root / "state")
        browser = fixture.browser_fixture_page() if chromium else contextlib.nullcontext()
        with browser as page:
            fixture.run(str(runtime), str(host), root, str(chromium) if chromium else None, page, False)
        verify_modern(fixture, root / "modern", runtime, host)
        verify_inventory(fixture, original_listener, root / "inventory", runtime, host)


if __name__ == "__main__":
    main()
