from spyne import Application, rpc, ServiceBase, Unicode
from spyne.protocol.soap import Soap11
from spyne.server.wsgi import WsgiApplication
from wsgiref.simple_server import make_server


class ConversorMensajes(ServiceBase):

    @rpc(Unicode, _returns=Unicode)
    def normalize(ctx, mensaje):
        """Elimina espacios en blanco repetidos de un mensaje."""
        return ' '.join((mensaje or '').split())


application = Application(
    services=[ConversorMensajes],
    tns='mensajeria.normalizador',
    in_protocol=Soap11(validator='lxml'),
    out_protocol=Soap11()
)

if __name__ == '__main__':
    wsgi_app = WsgiApplication(application)
    servidor = make_server('127.0.0.1', 8000, wsgi_app)
    print("Normalizador SOAP disponible en http://127.0.0.1:8000", flush=True)
    servidor.serve_forever()
