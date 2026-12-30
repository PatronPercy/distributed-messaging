"""Decide qué archivos puede descargar otro usuario."""

import os
import stat
from pathlib import Path
from typing import BinaryIO

MAX_FILE_BYTES = 10 * 1024 * 1024


class FileRefused(Exception):
    """El archivo pedido no está disponible para otros usuarios."""


class SharedFolder:
    """
    Sirve los archivos normales situados directamente en una carpeta.

    Las peticiones llevan solo un nombre de archivo. Todo lo que parezca una ruta
    se rechaza en lugar de limpiarse, y nunca se siguen enlaces simbólicos, así
    que una petición no puede llegar a un archivo de fuera de la carpeta.
    """

    def __init__(self, folder: str | Path):
        self.folder = Path(folder).resolve(strict=True)
        if not self.folder.is_dir():
            raise NotADirectoryError(self.folder)

    @staticmethod
    def check_name(name: str) -> str:
        if not name or name in (".", "..") or any(c in name for c in '/\\:\0'):
            raise FileRefused("solo se aceptan nombres de archivo, sin rutas")
        return name

    def open(self, name: str) -> tuple[BinaryIO, int]:
        """Devuelve el archivo abierto y su tamaño. Las comprobaciones usan el descriptor ya abierto."""
        path = self.folder / self.check_name(name)
        # O_NONBLOCK: abrir una tubería con nombre de la carpeta no debe bloquear.
        flags = os.O_RDONLY | getattr(os, "O_NOFOLLOW", 0) | getattr(os, "O_NONBLOCK", 0) | getattr(os, "O_BINARY", 0)
        if path.is_symlink():
            raise FileRefused("no es un archivo normal")
        try:
            descriptor = os.open(path, flags)
        except OSError as error:
            raise FileRefused("archivo no encontrado") from error
        info = os.fstat(descriptor)
        if not stat.S_ISREG(info.st_mode) or info.st_size > MAX_FILE_BYTES:
            os.close(descriptor)
            raise FileRefused("no es un archivo normal o es demasiado grande")
        return os.fdopen(descriptor, "rb"), info.st_size
