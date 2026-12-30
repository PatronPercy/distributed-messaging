# Mensajería distribuida

Un servicio de chat que combina tres formas de comunicar procesos: sockets TCP, ONC-RPC y SOAP. Un servidor concurrente en C guarda y entrega los mensajes, y los clientes se envían archivos directamente entre ellos.

## Cómo ejecutarlo

Con Docker:

```bash
docker build -t messaging-demo .
docker run --rm messaging-demo
```

Esto arranca todos los procesos y muestra una conversación entre dos usuarios. Salida real, abreviada:

```text
--- ana ---
enviado, mensaje 1
enviado, mensaje 2
mensaje 1 entregado
mensaje 2 entregado [archivo: informe.txt]

--- bruno ---
mensaje 1 de ana: hola soy ana
mensaje 2 de ana: te paso el informe [archivo: informe.txt]
recibidos 33 bytes
error: solo se aceptan nombres de archivo, sin rutas      <- pidió /etc/passwd

--- rpc ---
ana SEND
ana SENDATTACH informe.txt
bruno CONNECT
```

El primer mensaje se envió como `hola      soy    ana`: el servicio SOAP quita los espacios repetidos. Bruno no estaba conectado, así que los dos mensajes esperaron en el servidor.

Para usarlo a mano en Linux, instala los paquetes que indica el [Dockerfile](Dockerfile), ejecuta `make` y arranca:

```bash
./build/server -p 5000 &
mkdir -p mi-carpeta-compartida
python3 client/cli.py --share ./mi-carpeta-compartida
```

Con `LOG_RPC_IP=<equipo>`, el servidor envía sus operaciones a `build/log_server`, que necesita `rpcbind`. El servicio SOAP es `normalizer/normalizer_service.py`. Los dos son opcionales.

## Arquitectura

```mermaid
flowchart LR
  A[Cliente en Python] -- TCP --> S[Servidor concurrente en C]
  S -- "entregas, TCP" --> A
  S -- ONC-RPC --> L[Servidor de registro en C]
  A -- SOAP --> N[Normalizador de texto]
  A <-- "archivos, TCP" --> B[Otro cliente]
```

- Un hilo por conexión. Un mutex protege la lista de usuarios y otro, común a todas las colas, serializa las entregas para mantener su orden.
- Un mensaje sale de la cola solo después de escribirse en el receptor; entonces el emisor recibe la confirmación.
- El código RPC se genera a partir de `rpc/log.x` al compilar.
- Si el servicio SOAP no responde, el cliente normaliza el texto por su cuenta.

## Revisión de seguridad

Antes de publicarlo se probó la primera versión y se revisó su código, con ayuda de IA. Los cuatro problemas tienen pruebas de regresión.

| Problema en la primera versión | Ahora |
|---|---|
| Cualquier equipo que llegara a un cliente podía descargar cualquier archivo que su usuario pudiera leer, como `/etc/passwd` | Solo archivos normales situados directamente en una carpeta compartida; se rechazan las rutas y los enlaces simbólicos |
| Un cliente que colgaba antes de la respuesta paraba todo el servidor (`SIGPIPE`) | Se descarta la conexión y el servidor continúa |
| Muchos usuarios con nombres largos desbordaban un buffer de la pila en la lista de usuarios (detectado con AddressSanitizer) | Escrituras limitadas; las listas largas se cortan en una entrada completa |
| Los clientes elegían la dirección de entrega, así que se podía dirigir el servidor contra otros equipos (visto en el código, no reproducido) | Solo se aceptan la dirección del propio cliente y puertos sin privilegios |

También se añadieron plazos máximos para que un cliente que no responde no bloquee indefinidamente las entregas a los demás.

## Pruebas

```bash
docker run --rm messaging-demo make test
```

36 pruebas ejecutan procesos reales de servidor y cliente: entregas, mensajes pendientes, ocho emisores simultáneos, transferencia de archivos, registro RPC, servicio SOAP y los ataques anteriores. Las de mensajería y seguridad (34) también pasan con el servidor compilado con AddressSanitizer, UndefinedBehaviorSanitizer y ThreadSanitizer.

## Límites

No hay contraseñas ni cifrado: cualquiera que llegue al servidor puede usar cualquier nombre de usuario. Los datos se guardan en memoria. No lo ejecutes en una red que no sea de confianza.

## Autoría

Proyecto de un equipo de dos personas, hecho en 2026. Mi parte fue el envío de adjuntos, el registro RPC y el servicio SOAP. La otra persona escribió la mayor parte del núcleo del servidor y del almacenamiento de usuarios, y después revisó la integración RPC. Usé herramientas de IA como ayuda para escribir mi parte.

En esta versión, preparada en diciembre de 2026 con ayuda de IA, el cliente de Python, las funciones de red y las pruebas se escribieron desde cero. El servidor en C es el del equipo, con las correcciones anteriores.

## Tecnologías

C (pthreads, sockets) · Python 3.11 · ONC-RPC (libtirpc) · SOAP (Spyne, Zeep) · Docker · pytest

Publicado para mostrarlo en mi portfolio, con permiso del equipo. Todos los derechos reservados por los autores.
