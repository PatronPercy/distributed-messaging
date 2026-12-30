"""Cada prueba reproduce una forma de romper la primera versión o de abusar de ella."""

import os
import socket
import threading

import pytest
from conftest import wait_for
from messaging import RequestFailed


@pytest.fixture
def pair(make_client, tmp_path):
    owner, visitor = make_client("owner"), make_client("visitor")
    (tmp_path / "secret.txt").write_text("private")
    (owner.folder / "sub").mkdir()
    (owner.folder / "sub/inner.txt").write_text("private")
    (owner.folder / "link.txt").symlink_to(tmp_path / "secret.txt")
    os.mkfifo(owner.folder / "pipe")
    (owner.folder / "public.txt").write_text("public")
    (owner.folder / "empty.txt").write_text("")
    return owner, visitor


@pytest.mark.parametrize("name", [
    "/etc/passwd", "../secret.txt", "..", ".", "", "sub/inner.txt", "./public.txt",
    "sub", "link.txt", "pipe", "..\\secret.txt", "missing.txt",
])
def test_solo_se_sirven_archivos_de_la_carpeta_compartida(pair, tmp_path, name):
    _, visitor = pair
    target = tmp_path / "stolen"
    with pytest.raises(RequestFailed):
        visitor.get_file("owner", name, target)
    assert not target.exists()


@pytest.mark.parametrize("name,content", [("public.txt", "public"), ("empty.txt", "")])
def test_los_archivos_compartidos_se_sirven(pair, tmp_path, name, content):
    pair[1].get_file("owner", name, tmp_path / "copy")
    assert (tmp_path / "copy").read_text() == content


def test_no_se_pueden_ofrecer_rutas_privadas(pair):
    from shared_files import FileRefused
    with pytest.raises(FileRefused):
        pair[0].send("visitor", "mira", "/etc/passwd")


def test_un_cliente_que_cuelga_no_para_el_servidor(server, make_client):
    make_client("ana")
    for _ in range(200):
        server.raw(b"USERS", b"ana", reply=0)
    assert server.alive()


def test_una_lista_larga_de_usuarios_no_desborda(server):
    names = [b"%03d" % i + b"u" * 250 for i in range(260)]
    for name in names:
        assert server.raw(b"REGISTER", name) == b"\0"
        assert server.raw(b"CONNECT", name, b"127.0.0.1", b"50000") == b"\0"
    assert server.raw(b"USERS", names[0]) == b"\0"
    assert server.alive()


def test_un_nombre_con_salto_de_linea_se_rechaza(server):
    assert server.raw(b"REGISTER", b"a\nb") == b"\2"


def test_un_campo_demasiado_largo_se_rechaza(server):
    with pytest.raises((ConnectionError, AssertionError)):
        assert server.raw(b"REGISTER", b"x" * 256) == b"\0"
    assert server.raw(b"UNREGISTER", b"x" * 255) == b"\1"


@pytest.mark.parametrize("ip,port", [
    (b"10.0.0.1", b"50000"), (b"not-an-ip", b"50000"), (b"127.0.0.1", b"80"),
    (b"127.0.0.1", b"-1"), (b"127.0.0.1", b"99999"), (b"127.0.0.1", b"5e4"),
])
def test_las_entregas_no_se_pueden_dirigir_a_terceros(server, ip, port):
    server.raw(b"REGISTER", b"eve")
    assert server.raw(b"CONNECT", b"eve", ip, port) == b"\3"


def test_un_receptor_mudo_no_bloquea_otras_entregas(server, make_client):
    ana, bruno = make_client("ana"), make_client("bruno")
    with socket.create_server(("127.0.0.1", 0), backlog=0) as mute:
        fillers = [socket.socket() for _ in range(4)]  # Llena la cola para que connect() se quede esperando.
        for f in fillers:
            f.setblocking(False)
            f.connect_ex(mute.getsockname())
        server.raw(b"REGISTER", b"mute")
        server.raw(b"CONNECT", b"mute", b"127.0.0.1", str(mute.getsockname()[1]).encode())
        threading.Thread(target=lambda: ana.send("mute", "hi"), daemon=True).start()
        ana.send("bruno", "sigue funcionando")
        assert wait_for(lambda: bruno.inbox, 12)
        for f in fillers:
            f.close()
