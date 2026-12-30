import os
import signal
import socket
import subprocess
import sys
import time
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "client"))

from messaging import MessagingClient  # noqa: E402


def wait_for(condition, seconds=5):
    limit = time.monotonic() + seconds
    while time.monotonic() < limit:
        if condition():
            return True
        time.sleep(0.02)
    return False


def port_open(port):
    with socket.socket() as probe:
        return probe.connect_ex(("127.0.0.1", port)) == 0


class Server:
    host = "127.0.0.1"

    def __init__(self, log_host=None):
        with socket.create_server((self.host, 0)) as free:
            self.port = free.getsockname()[1]
        env = {**os.environ, **({"LOG_RPC_IP": log_host} if log_host else {})}
        env.pop("LOG_RPC_IP", None) if not log_host else None
        self.process = subprocess.Popen([ROOT / "build/server", "-p", str(self.port)],
                                        stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, env=env)
        assert wait_for(lambda: port_open(self.port)), "el servidor no arrancó"

    def raw(self, *fields: bytes, reply=1):
        with socket.create_connection((self.host, self.port), 5) as sock:
            sock.sendall(b"".join(field + b"\0" for field in fields))
            return sock.recv(reply) if reply else b""

    def alive(self):
        return self.process.poll() is None

    def stop(self):
        self.process.send_signal(signal.SIGKILL)
        return self.process.communicate()[1].decode()


@pytest.fixture
def server():
    instance = Server()
    yield instance
    alive, errors = instance.alive(), instance.stop()
    assert alive and "Sanitizer" not in errors, errors


@pytest.fixture
def make_client(server, tmp_path):
    clients = []

    def make(name, register=True, connect=True):
        folder = tmp_path / name
        folder.mkdir(exist_ok=True)
        inbox = []
        client = MessagingClient(server.host, server.port, folder, inbox.append)
        client.inbox, client.folder = inbox, folder
        if register:
            client.register(name)
        if connect:
            client.connect(name)
        clients.append(client)
        return client

    yield make
    for client in clients:
        if client.user:
            try:
                client.disconnect()
            except Exception:
                pass
