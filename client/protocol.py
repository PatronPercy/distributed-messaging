"""Formato común a todas las conexiones: campos UTF-8 terminados en NUL."""

import socket

MAX_FIELD = 255
TIMEOUT_SECONDS = 5


class ProtocolError(Exception):
    """El otro extremo cerró antes de tiempo o envió algo fuera de formato."""


def encode_field(text: str) -> bytes:
    data = text.encode("utf-8")
    if b"\0" in data or len(data) > MAX_FIELD:
        raise ProtocolError(f"cada campo debe ocupar {MAX_FIELD} bytes como máximo y no contener NUL")
    return data + b"\0"


def send_fields(sock: socket.socket, *fields: str) -> None:
    sock.sendall(b"".join(encode_field(field) for field in fields))


def read_exact(sock: socket.socket, size: int) -> bytes:
    chunks = bytearray()
    while len(chunks) < size:
        chunk = sock.recv(min(65536, size - len(chunks)))
        if not chunk:
            raise ProtocolError("la conexión se cerró antes de tiempo")
        chunks += chunk
    return bytes(chunks)


def read_field(sock: socket.socket, limit: int = MAX_FIELD) -> str:
    data = bytearray()
    while (byte := read_exact(sock, 1)) != b"\0":
        data += byte
        if len(data) > limit:
            raise ProtocolError("campo demasiado largo")
    try:
        return data.decode("utf-8")
    except UnicodeDecodeError as error:
        raise ProtocolError("el campo no es UTF-8") from error
