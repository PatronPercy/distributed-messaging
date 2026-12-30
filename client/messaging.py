"""Cliente de mensajería: habla con el servidor e intercambia archivos con otros clientes."""

import os
import socket
import tempfile
import threading
from pathlib import Path
from typing import Callable

from protocol import MAX_FIELD, TIMEOUT_SECONDS, ProtocolError, read_exact, read_field, send_fields
from shared_files import MAX_FILE_BYTES, FileRefused, SharedFolder

NORMALIZER_WSDL = "http://127.0.0.1:8000/?wsdl"


class RequestFailed(Exception):
    """El servidor o el otro cliente respondió con un error."""


def normalize(message: str) -> str:
    """Quita los espacios repetidos con el servicio SOAP, o en local si no responde."""
    try:
        import zeep
        from zeep.transports import Transport

        service = zeep.Client(NORMALIZER_WSDL, transport=Transport(timeout=2, operation_timeout=2)).service
        return service.normalize(message) or ""
    except Exception:  # El servicio es opcional: ante cualquier fallo se usa la versión local.
        return " ".join(message.split())


class MessagingClient:
    def __init__(self, host: str, port: int, shared: str | Path, notify: Callable[[str], None] = print):
        self.server = (host, port)
        self.shared = SharedFolder(shared)
        self.notify = notify
        self.user: str | None = None
        self.peers: dict[str, tuple[str, int]] = {}
        self._listener: socket.socket | None = None

    # --- Peticiones al servidor -------------------------------------------

    def _request(self, *fields: str, errors: dict[int, str], replies: int = 0) -> list[str]:
        """Una petición por conexión: se envían los campos y se recibe un byte de estado y `replies` campos."""
        with socket.create_connection(self.server, TIMEOUT_SECONDS) as sock:
            send_fields(sock, *fields)
            code = read_exact(sock, 1)[0]
            if code != 0:
                raise RequestFailed(errors.get(code, "el servidor rechazó la petición"))
            return [read_field(sock) for _ in range(replies)]

    def register(self, user: str) -> None:
        self._request("REGISTER", user, errors={1: "el nombre de usuario ya existe"})

    def unregister(self, user: str) -> None:
        self._request("UNREGISTER", user, errors={1: "el usuario no existe"})

    def connect(self, user: str) -> None:
        if self.user is not None:
            raise RequestFailed("ya hay una sesión abierta")
        # Escucha en la dirección que llega al servidor, no en todas las interfaces.
        with socket.create_connection(self.server, TIMEOUT_SECONDS) as probe:
            address = probe.getsockname()[0]
        listener = socket.create_server((address, 0))
        self._listener = listener
        threading.Thread(target=self._accept_loop, args=(listener,), daemon=True).start()
        try:
            self._request("CONNECT", user, address, str(listener.getsockname()[1]),
                          errors={1: "el usuario no existe", 2: "el usuario ya está conectado"})
        except Exception:
            self._stop_listener()
            raise
        self.user = user

    def disconnect(self) -> None:
        user = self._require_user()
        self.user = None
        self._stop_listener()
        self._request("DISCONNECT", user, errors={1: "el usuario no existe", 2: "el usuario no está conectado"})

    def users(self) -> dict[str, tuple[str, int]]:
        user = self._require_user()
        with socket.create_connection(self.server, TIMEOUT_SECONDS) as sock:
            send_fields(sock, "USERS", user)
            if read_exact(sock, 1)[0] != 0:
                raise RequestFailed("el usuario no está conectado")
            peers = {}
            for _ in range(int(read_field(sock))):
                name, ip, port = read_field(sock, MAX_FIELD + 40).rsplit(" :: ", 2)
                peers[name] = (ip, int(port))
        self.peers = peers
        return peers

    def send(self, to: str, message: str, file_name: str | None = None) -> int:
        """Envía un mensaje y devuelve su número. Del adjunto solo viaja el nombre."""
        user, text = self._require_user(), normalize(message)
        errors = {1: "el usuario no existe"}
        if file_name is None:
            return int(self._request("SEND", user, to, text, errors=errors, replies=1)[0])
        self.shared.open(file_name)[0].close()  # Falla ya si el otro usuario no podría descargarlo.
        return int(self._request("SENDATTACH", user, to, text, file_name, errors=errors, replies=1)[0])

    def _require_user(self) -> str:
        if self.user is None:
            raise RequestFailed("no hay ninguna sesión abierta")
        return self.user

    # --- Transferencia de archivos entre clientes -------------------------

    def get_file(self, owner: str, file_name: str, destination: str | Path) -> int:
        user = self._require_user()
        address = self.users().get(owner)
        if address is None:
            raise RequestFailed("el usuario no está conectado")
        with socket.create_connection(address, TIMEOUT_SECONDS) as sock:
            send_fields(sock, "GET FILE", user, file_name)
            if read_field(sock) != "OK":
                raise RequestFailed(read_field(sock))
            size = int(read_field(sock))
            if not 0 <= size <= MAX_FILE_BYTES:
                raise ProtocolError("el tamaño anunciado está fuera de los límites")
            content = read_exact(sock, size)
        # Escribe junto al destino y renombra: un fallo no deja archivos a medias.
        destination = Path(destination)
        descriptor, temporary = tempfile.mkstemp(dir=destination.parent)
        try:
            with os.fdopen(descriptor, "wb") as output:
                output.write(content)
            os.replace(temporary, destination)
        except BaseException:
            os.unlink(temporary)
            raise
        return size

    # --- Recepción de entregas y peticiones de archivos -------------------

    def _accept_loop(self, listener: socket.socket) -> None:
        while True:
            try:
                connection, _ = listener.accept()
            except OSError:
                return  # Se cerró el socket de escucha.
            threading.Thread(target=self._serve, args=(connection,), daemon=True).start()

    def _serve(self, connection: socket.socket) -> None:
        with connection:
            connection.settimeout(TIMEOUT_SECONDS)
            try:
                self._handle(connection)
            except (OSError, ProtocolError):
                pass  # Un cliente con fallos no debe afectar a los demás.

    def _handle(self, connection: socket.socket) -> None:
        operation = read_field(connection)
        if operation == "SEND MESSAGE":
            sender, number, text = (read_field(connection) for _ in range(3))
            self.notify(f"mensaje {number} de {sender}: {text}")
        elif operation == "SEND MESSAGE ATTACH":
            sender, number, text, file_name = (read_field(connection) for _ in range(4))
            self.notify(f"mensaje {number} de {sender}: {text} [archivo: {file_name}]")
        elif operation == "SEND MESS ACK":
            self.notify(f"mensaje {read_field(connection)} entregado")
        elif operation == "SEND MESS ATTACH ACK":
            number, file_name = (read_field(connection) for _ in range(2))
            self.notify(f"mensaje {number} entregado [archivo: {file_name}]")
        elif operation == "GET FILE":
            read_field(connection)  # Nombre de quien pide: no está autenticado, así que no da ningún permiso.
            self._send_file(connection, read_field(connection))

    def _send_file(self, connection: socket.socket, name: str) -> None:
        try:
            source, size = self.shared.open(name)
        except FileRefused as reason:
            send_fields(connection, "ERROR", str(reason))
            return
        with source:
            send_fields(connection, "OK", str(size))
            if size:
                connection.sendfile(source, count=size)

    def _stop_listener(self) -> None:
        if self._listener is not None:
            try:
                self._listener.shutdown(socket.SHUT_RDWR)  # Despierta a accept() en Linux.
            except OSError:
                pass
            self._listener.close()
            self._listener = None
