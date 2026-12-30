from concurrent.futures import ThreadPoolExecutor

import pytest
from conftest import wait_for
from messaging import RequestFailed
from protocol import ProtocolError


def test_reglas_de_registro(make_client):
    ana = make_client("ana", connect=False)
    with pytest.raises(RequestFailed, match="ya existe"):
        ana.register("ana")
    ana.unregister("ana")
    with pytest.raises(RequestFailed, match="no existe"):
        ana.connect("ana")


def test_mensaje_y_confirmacion(make_client):
    ana, bruno = make_client("ana"), make_client("bruno")
    assert ana.send("bruno", "hola   soy\tana") == 1
    assert wait_for(lambda: ana.inbox and bruno.inbox)
    assert bruno.inbox == ["mensaje 1 de ana: hola soy ana"]
    assert ana.inbox == ["mensaje 1 entregado"]


def test_los_mensajes_pendientes_llegan_al_conectar(make_client):
    ana, bruno = make_client("ana"), make_client("bruno", connect=False)
    for i in range(20):
        ana.send("bruno", f"n{i}")
    assert bruno.inbox == []
    bruno.connect("bruno")
    assert wait_for(lambda: len(bruno.inbox) == 20)
    assert wait_for(lambda: len(ana.inbox) == 20)
    # Cada entrega usa su propia conexión: se comparan los números, no el orden de los hilos.
    assert sorted(int(m.split()[1]) for m in bruno.inbox) == list(range(1, 21))


def test_destinatario_desconocido(make_client):
    with pytest.raises(RequestFailed, match="no existe"):
        make_client("ana").send("nadie", "hola")


def test_un_mensaje_demasiado_largo_no_se_envia(make_client):
    with pytest.raises(ProtocolError):
        make_client("ana").send("ana", "ñ" * 200)  # 200 caracteres, 400 bytes


def test_envios_simultaneos_sin_perdidas(make_client):
    inbox = make_client("inbox")
    senders = [make_client(f"s{i}") for i in range(8)]
    with ThreadPoolExecutor(8) as pool:
        numbers = list(pool.map(lambda c: [c.send("inbox", f"{c.user}-{i}") for i in range(15)], senders))
    assert all(n == list(range(1, 16)) for n in numbers)
    assert wait_for(lambda: len(inbox.inbox) == 120, 15)
    assert len(set(inbox.inbox)) == 120


def test_adjunto_de_un_cliente_a_otro(make_client, tmp_path):
    ana, bruno = make_client("ana"), make_client("bruno")
    content = bytes(range(256)) * 1000
    (ana.folder / "informe.bin").write_bytes(content)
    ana.send("bruno", "va adjunto", "informe.bin")
    assert wait_for(lambda: bruno.inbox == ["mensaje 1 de ana: va adjunto [archivo: informe.bin]"])
    assert bruno.get_file("ana", "informe.bin", tmp_path / "copia.bin") == len(content)
    assert (tmp_path / "copia.bin").read_bytes() == content


def test_users_muestra_solo_a_los_conectados(make_client):
    ana = make_client("ana")
    make_client("bruno", connect=False)
    assert list(ana.users()) == ["ana"]
