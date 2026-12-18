# SPDX-License-Identifier: Apache-2.0
"""Check startup, peer policy, repeated replies and graceful shutdown on one listener."""

import hashlib
import http.client
import os
from pathlib import Path
import secrets
import socket
import ssl
import subprocess
import sys
import tempfile
from urllib.parse import urlsplit


def openssl(*arguments):
    subprocess.run(["openssl", *arguments], check=True, capture_output=True, timeout=5)


def issue(name, extensions):
    Path(name + ".ext").write_text(extensions, encoding="ascii")
    openssl("req", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes",
            "-subj", "/CN=" + name, "-keyout", name + ".key", "-out", name + ".csr")
    openssl("x509", "-req", "-in", name + ".csr", "-CA", "ca.crt", "-CAkey", "ca.key",
            "-CAcreateserial", "-days", "1", "-extfile", name + ".ext", "-out", name + ".crt")


def request(port, context):
    connection = http.client.HTTPSConnection("127.0.0.1", port, context=context, timeout=3)
    try:
        connection.request("POST", "/mcp", body=b"")
        response = connection.getresponse()
        return response.status, response.read()
    finally:
        connection.close()


def check_listener(host, count):
    openssl("req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1",
            "-nodes", "-days", "1", "-subj", "/CN=fixture", "-keyout", "ca.key", "-out", "ca.crt")
    issue("server", "subjectAltName=IP:127.0.0.1\nextendedKeyUsage=serverAuth\n")
    issue("client", "extendedKeyUsage=clientAuth\n")
    issue("unlisted", "extendedKeyUsage=clientAuth\n")
    der = ssl.PEM_cert_to_DER_cert(Path("client.crt").read_text(encoding="ascii"))
    tail = ["ca.crt", hashlib.sha256(der).hexdigest(), "12345"]
    env = dict(os.environ, DOCKPIPE_MCP_TOKEN=secrets.token_hex(24))
    invalid = subprocess.run([host, "server.crt", "client.key", *tail], env=env,
                             capture_output=True, timeout=5)
    if invalid.returncode <= 0 or invalid.stdout:
        raise RuntimeError("mismatched identity must fail without announcing readiness")

    with subprocess.Popen([host, "server.crt", "server.key", *tail], env=env,
                          stdout=subprocess.PIPE, text=True) as process:
        try:
            address = urlsplit(process.stdout.readline().strip())
            if address.scheme != "https" or address.hostname != "127.0.0.1" or not address.port:
                raise RuntimeError("missing listener readiness")
            for peer in (None, "unlisted"):
                context = ssl.create_default_context(cafile="ca.crt")
                if peer:
                    context.load_cert_chain(peer + ".crt", peer + ".key")
                try:
                    status, _ = request(address.port, context)
                except (ssl.SSLError, ConnectionError, http.client.RemoteDisconnected):
                    continue
                if status != 403:
                    raise RuntimeError("unexpected response for an unauthorized peer")

            context = ssl.create_default_context(cafile="ca.crt")
            context.load_cert_chain("client.crt", "client.key")
            for index in range(count):
                status, body = request(address.port, context)
                if status != 401 or not body:
                    raise RuntimeError(f"missing nonempty authorization reply at request {index + 1}")
        finally:
            process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                raise
        if process.returncode != 0:
            raise RuntimeError("listener exited abnormally")
        with socket.socket() as probe:
            probe.settimeout(2)
            try:
                probe.connect(("127.0.0.1", address.port))
            except ConnectionRefusedError:
                return
            raise RuntimeError("listener remained open after shutdown")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        os.chdir(directory)
        check_listener(sys.argv[1], int(sys.argv[2]))
