#include "usuarios.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

pthread_mutex_t mtx = PTHREAD_MUTEX_INITIALIZER;

Usuario *HEADER = NULL;
Usuario *TAIL = NULL;

int registrar(char *nombre) {
    Usuario *aux;

    /* Validación del nombre */
    /* La lista de usuarios se envía separada por saltos de línea: un nombre no puede contenerlos */
    if (nombre == NULL || strlen(nombre) > 255 || strchr(nombre, '\n') != NULL) {
        return 2;
    }

    pthread_mutex_lock(&mtx);

    /* Comprobación de existencia */
    aux = HEADER;
    while (aux != NULL) {
        if (strcmp(aux->nombre, nombre) == 0) {
            pthread_mutex_unlock(&mtx);
            return 1;
        }
        aux = aux->siguiente;
    }

    /* Creación del nuevo usuario */
    aux = (Usuario *)malloc(sizeof(Usuario));
    if (aux == NULL) {
        pthread_mutex_unlock(&mtx);
        return 2;
    }

    /* Relleno de los campos del nuevo usuario */
    strncpy(aux->nombre, nombre, 255);
    aux->nombre[255] = '\0';
    aux->conectado = 0;
    aux->ip[0] = '\0';
    aux->puerto[0] = '\0';
    aux->id_ultimo_mensaje = 0;
    aux->primer_mensaje = NULL;
    aux->ultimo_mensaje = NULL;
    aux->siguiente = NULL;

    /* Caso 1: Lista inicialmente vacía */
    if (HEADER == NULL) {
        HEADER = aux;
        TAIL = aux;
        pthread_mutex_unlock(&mtx);
        return 0;
    }

    /* Caso 2: Lista no vacía */
    TAIL->siguiente = aux;
    TAIL = aux;

    pthread_mutex_unlock(&mtx);
    return 0;
}

int darse_de_baja(char *nombre) {
    Usuario *aux;
    Usuario *prev = NULL;
    Mensaje *msg;
    Mensaje *tmp;

    /* Validación del nombre */
    if (nombre == NULL || strlen(nombre) > 255) {
        return 2;
    }

    pthread_mutex_lock(&mtx);

    /* Búsqueda del usuario a eliminar */
    aux = HEADER;
    while (aux != NULL && strcmp(aux->nombre, nombre) != 0) {
        prev = aux;
        aux = aux->siguiente;
    }

    /* Usuario no encontrado */
    if (aux == NULL) {
        pthread_mutex_unlock(&mtx);
        return 1;
    }

    /* Caso 1: Primer y único elemento */
    if (aux == HEADER && aux == TAIL) {
        HEADER = NULL;
        TAIL = NULL;
    }
    /* Caso 2: Primer elemento */
    else if (aux == HEADER) {
        HEADER = aux->siguiente;
    }
    /* Caso 3: Último elemento */
    else if (aux == TAIL) {
        prev->siguiente = NULL;
        TAIL = prev;
    }
    /* Caso 4: Elemento intermedio */
    else {
        prev->siguiente = aux->siguiente;
    }

    /* Liberación de la memoria del usuario y sus mensajes */
    msg = aux->primer_mensaje;
    while (msg != NULL) {
        tmp = msg;
        msg = msg->siguiente;
        free(tmp);
    }

    free(aux);

    pthread_mutex_unlock(&mtx);
    return 0;
}

int conectar(char *nombre, char *ip, char *port) {
    Usuario *aux;

    /* Validación de parámetros */
    if (nombre == NULL || strlen(nombre) > 255) {
        return 3;
    }
    if (ip == NULL || strlen(ip) >= INET_ADDRSTRLEN) {
        return 3;
    }
    if (port == NULL || strlen(port) > 5) {
        return 3;
    }

    pthread_mutex_lock(&mtx);

    /* Búsqueda del usuario a conectar */
    aux = HEADER;
    while (aux != NULL && strcmp(aux->nombre, nombre) != 0) {
        aux = aux->siguiente;
    }

    /* Usuario no encontrado */
    if (aux == NULL) {
        pthread_mutex_unlock(&mtx);
        return 1;
    }
    /* Usuario ya conectado */
    if (aux->conectado == 1) {
        pthread_mutex_unlock(&mtx);
        return 2;
    }

    /* Conexión del usuario */
    aux->conectado = 1;
    strcpy(aux->ip, ip);
    strcpy(aux->puerto, port);

    pthread_mutex_unlock(&mtx);
    return 0;
}

int desconectar(char *nombre) {
    Usuario *aux;

    /* Validación del nombre */
    if (nombre == NULL || strlen(nombre) > 255) {
        return 3;
    }

    pthread_mutex_lock(&mtx);

    /* Búsqueda del usuario a desconectar */
    aux = HEADER;
    while (aux != NULL && strcmp(aux->nombre, nombre) != 0) {
        aux = aux->siguiente;
    }

    /* Usuario no encontrado */
    if (aux == NULL) {
        pthread_mutex_unlock(&mtx);
        return 1;
    }
    /* Usuario ya desconectado */
    if (aux->conectado == 0) {
        pthread_mutex_unlock(&mtx);
        return 2;
    }

    /* Desconexión del usuario */
    aux->conectado = 0;
    aux->ip[0] = '\0';
    aux->puerto[0] = '\0';

    pthread_mutex_unlock(&mtx);
    return 0;
}

int enviar(char *emisor, char *receptor, char *mensaje, char *fichero, unsigned int *id_mensaje) {
    Usuario *usuario_receptor;
    Usuario *usuario_emisor;
    Mensaje *nuevo_mensaje;

    /* Validación de parámetros */
    if (emisor == NULL || strlen(emisor) > 255) {
        return 2;
    }
    if (receptor == NULL || strlen(receptor) > 255) {
        return 2;
    }
    if (mensaje == NULL || strlen(mensaje) > 255) {
        return 2;
    }
    if (fichero == NULL || strlen(fichero) > 255) {
        return 2;
    }

    pthread_mutex_lock(&mtx);

    usuario_receptor = HEADER;
    while (usuario_receptor != NULL && strcmp(usuario_receptor->nombre, receptor) != 0) {
        usuario_receptor = usuario_receptor->siguiente;
    }

    usuario_emisor = HEADER;
    while (usuario_emisor != NULL && strcmp(usuario_emisor->nombre, emisor) != 0) {
        usuario_emisor = usuario_emisor->siguiente;
    }

    /* Usuarios no existentes */
    if (usuario_receptor == NULL || usuario_emisor == NULL) {
        pthread_mutex_unlock(&mtx);
        return 1;
    }

    nuevo_mensaje = (Mensaje *)malloc(sizeof(Mensaje));
    if (nuevo_mensaje == NULL) {
        pthread_mutex_unlock(&mtx);
        return 2;
    }

    /* Asignación del identificador del mensaje */
    usuario_emisor->id_ultimo_mensaje++;
    if (usuario_emisor->id_ultimo_mensaje == 0) {
        usuario_emisor->id_ultimo_mensaje = 1;
    }

    strncpy(nuevo_mensaje->emisor, emisor, 255);
    nuevo_mensaje->emisor[255] = '\0';
    strncpy(nuevo_mensaje->receptor, receptor, 255);
    nuevo_mensaje->receptor[255] = '\0';
    strncpy(nuevo_mensaje->contenido, mensaje, 255);
    nuevo_mensaje->contenido[255] = '\0';
    strncpy(nuevo_mensaje->fichero_adjunto, fichero, 255);
    nuevo_mensaje->fichero_adjunto[255] = '\0';
    nuevo_mensaje->id_mensaje = usuario_emisor->id_ultimo_mensaje;
    nuevo_mensaje->siguiente = NULL;

    if (id_mensaje != NULL) {
        *id_mensaje = nuevo_mensaje->id_mensaje;
    }

    /* Inserción al final de la cola de mensajes pendientes */
    if (usuario_receptor->primer_mensaje == NULL) {
        usuario_receptor->primer_mensaje = nuevo_mensaje;
        usuario_receptor->ultimo_mensaje = nuevo_mensaje;
    }
    else {
        usuario_receptor->ultimo_mensaje->siguiente = nuevo_mensaje;
        usuario_receptor->ultimo_mensaje = nuevo_mensaje;
    }

    pthread_mutex_unlock(&mtx);
    return 0;
}

int ver_primer_mensaje(char *usuario, Mensaje *mensaje) {
    Usuario *aux;

    if (usuario == NULL || mensaje == NULL) {
        return 1;
    }

    pthread_mutex_lock(&mtx);

    aux = HEADER;
    while (aux != NULL && strcmp(aux->nombre, usuario) != 0) {
        aux = aux->siguiente;
    }
    if (aux == NULL || aux->primer_mensaje == NULL) {
        pthread_mutex_unlock(&mtx);
        return 1;
    }

    *mensaje = *(aux->primer_mensaje);
    mensaje->siguiente = NULL;

    pthread_mutex_unlock(&mtx);
    return 0;
}

int eliminar_primer_mensaje(char *usuario) {
    Usuario *aux;
    Mensaje *tmp;

    if (usuario == NULL) {
        return 1;
    }

    pthread_mutex_lock(&mtx);

    aux = HEADER;
    while (aux != NULL && strcmp(aux->nombre, usuario) != 0) {
        aux = aux->siguiente;
    }
    if (aux == NULL || aux->primer_mensaje == NULL) {
        pthread_mutex_unlock(&mtx);
        return 1;
    }

    tmp = aux->primer_mensaje;
    aux->primer_mensaje = tmp->siguiente;
    if (aux->primer_mensaje == NULL) {
        aux->ultimo_mensaje = NULL;
    }

    free(tmp);

    pthread_mutex_unlock(&mtx);
    return 0;
}

int obtener_direccion_usuario(char *usuario, char *ip, char *puerto) {
    Usuario *aux;

    if (usuario == NULL || ip == NULL || puerto == NULL) {
        return 3;
    }

    pthread_mutex_lock(&mtx);

    aux = HEADER;
    while (aux != NULL && strcmp(aux->nombre, usuario) != 0) {
        aux = aux->siguiente;
    }
    if (aux == NULL) {
        pthread_mutex_unlock(&mtx);
        return 1;
    }
    if (aux->conectado == 0) {
        pthread_mutex_unlock(&mtx);
        return 2;
    }

    strcpy(ip, aux->ip);
    strcpy(puerto, aux->puerto);

    pthread_mutex_unlock(&mtx);
    return 0;
}

int users(char *nombre, char *usuarios, size_t capacidad, int *num_conectados) {
    Usuario *aux;
    size_t usado = 0;
    int escrito;
    Usuario *solicitante = NULL;
    int contador = 0;

    if (nombre == NULL || usuarios == NULL || capacidad == 0 || num_conectados == NULL) {
        return 2;
    }

    pthread_mutex_lock(&mtx);

    /* Busqueda del usuario que realiza la peticion por nombre */
    aux = HEADER;
    while (aux != NULL && solicitante == NULL) {
        if (strcmp(aux->nombre, nombre) == 0) {
            solicitante = aux;
            break;
        }
        aux = aux->siguiente;
    }

    if (solicitante == NULL) {
        pthread_mutex_unlock(&mtx);
        return 2;
    }

    if (solicitante->conectado == 0) {
        pthread_mutex_unlock(&mtx);
        return 1;
    }

    usuarios[0] = '\0';

    /* Construcción de la lista de usuarios conectados con IP y puerto */
    aux = HEADER;
    while (aux != NULL) {
        if (aux->conectado == 1) {
            escrito = snprintf(usuarios + usado, capacidad - usado, "%s :: %s :: %s\n",
                               aux->nombre, aux->ip, aux->puerto);
            if (escrito < 0 || (size_t)escrito >= capacidad - usado) {
                /* No cabe: se descarta la entrada incompleta y se para */
                usuarios[usado] = '\0';
                break;
            }
            usado += (size_t)escrito;
            contador++;
        }
        aux = aux->siguiente;
    }

    *num_conectados = contador;

    pthread_mutex_unlock(&mtx);
    return 0;
}
