"""Servicios opcionales: registro ONC-RPC y normalizador SOAP."""

import shutil
import subprocess
import sys

import pytest
from conftest import ROOT, Server, port_open, wait_for


@pytest.mark.skipif(not shutil.which("rpcbind"), reason="rpcbind no está instalado")
def test_las_operaciones_llegan_al_registro_rpc(tmp_path):
    if not port_open(111):
        subprocess.run(["rpcbind"], check=True)
        assert wait_for(lambda: port_open(111))
    output = tmp_path / "log"
    with output.open("w") as sink:
        logger = subprocess.Popen([ROOT / "build/log_server"], stdout=sink)
        try:
            assert wait_for(lambda: "536871065" in subprocess.run(  # 0x20000099
                ["rpcinfo", "-p", "127.0.0.1"], capture_output=True, text=True).stdout)
            server = Server(log_host="127.0.0.1")
            server.raw(b"REGISTER", b"ana")
            server.raw(b"SENDATTACH", b"ana", b"ana", b"hi", b"report.txt")
            server.stop()
        finally:
            logger.kill()
            logger.wait()
    assert output.read_text().splitlines() == ["ana REGISTER", "ana SENDATTACH report.txt"]


def test_normalizador_soap():
    zeep = pytest.importorskip("zeep")
    pytest.importorskip("spyne")
    service = subprocess.Popen([sys.executable, ROOT / "normalizer/normalizer_service.py"],
                               stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    try:
        assert wait_for(lambda: port_open(8000), 15), service.stderr.read() if service.poll() is not None else "no respondió a tiempo"
        client = zeep.Client("http://127.0.0.1:8000/?wsdl")
        assert client.service.normalize("  a \t b\n c ") == "a b c"
    finally:
        service.kill()
        service.wait()
