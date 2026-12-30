"""Consola interactiva: python3 client/cli.py --server 127.0.0.1 --port 5000 --share ./shared"""

import argparse
import cmd

from messaging import MessagingClient, RequestFailed
from protocol import ProtocolError
from shared_files import FileRefused


class Shell(cmd.Cmd):
    intro = "Escribe help para ver los comandos."
    prompt = "> "

    def __init__(self, client: MessagingClient):
        super().__init__()
        self.client = client

    def onecmd(self, line: str) -> bool:
        name, _, rest = line.strip().partition(" ")
        try:
            return bool(super().onecmd(f"{name.lower()} {rest}".strip()))
        except (RequestFailed, ProtocolError, FileRefused, OSError) as error:
            print(f"error: {error}")
        except ValueError:
            print("error: argumentos incorrectos, consulta: help", name.lower())
        return False

    def emptyline(self) -> bool:
        return False

    def do_register(self, line):
        """register <usuario>: crea un usuario"""
        (user,) = line.split()
        self.client.register(user)
        print("usuario registrado")

    def do_unregister(self, line):
        """unregister <usuario>: borra un usuario"""
        (user,) = line.split()
        self.client.unregister(user)
        print("usuario borrado")

    def do_connect(self, line):
        """connect <usuario>: conecta y recibe los mensajes pendientes"""
        (user,) = line.split()
        self.client.connect(user)
        print("conectado")

    def do_disconnect(self, line):
        """disconnect: desconecta"""
        self.client.disconnect()
        print("desconectado")

    def do_users(self, line):
        """users: muestra los usuarios conectados"""
        for name, (ip, port) in self.client.users().items():
            print(f"{name} ({ip}:{port})")

    def do_send(self, line):
        """send <usuario> <mensaje>: envía un mensaje; se guarda si el usuario no está conectado"""
        user, message = line.split(maxsplit=1)
        print("enviado, mensaje", self.client.send(user, message))

    def do_sendattach(self, line):
        """sendattach <usuario> <archivo> <mensaje>: envía un mensaje que ofrece un archivo compartido"""
        user, file_name, message = line.split(maxsplit=2)
        print("enviado, mensaje", self.client.send(user, message, file_name))

    def do_getfile(self, line):
        """getfile <usuario> <archivo> <destino>: descarga un archivo que comparte otro usuario"""
        user, file_name, destination = line.split()
        print("recibidos", self.client.get_file(user, file_name, destination), "bytes")

    def do_quit(self, line):
        """quit: desconecta y sale"""
        if self.client.user:
            self.client.disconnect()
        return True

    do_eof = do_quit


def main() -> None:
    parser = argparse.ArgumentParser(description="Cliente de mensajería")
    parser.add_argument("--server", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=5000)
    parser.add_argument("--share", required=True, help="carpeta cuyos archivos podrán descargar otros usuarios")
    args = parser.parse_args()
    Shell(MessagingClient(args.server, args.port, args.share)).cmdloop()


if __name__ == "__main__":
    main()
