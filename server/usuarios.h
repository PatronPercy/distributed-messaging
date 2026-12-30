#ifndef USUARIOS_H
#define USUARIOS_H

#include <netinet/in.h>
#include <stddef.h>

/* Estructuras de mensaje */
typedef struct Mensaje {
    char emisor[256];
    char receptor[256];
    unsigned int id_mensaje;
    char contenido[256];
    char fichero_adjunto[256];

    struct Mensaje *siguiente;
} Mensaje;

/* Estructura de usuario */
typedef struct Usuario {
    char nombre[256];
    int conectado;
    char ip[INET_ADDRSTRLEN];
    char puerto[6];

    unsigned int id_ultimo_mensaje;

    struct Mensaje *primer_mensaje;
    struct Mensaje *ultimo_mensaje;
    struct Usuario *siguiente;
} Usuario;

/* Prototipos de funciones */
int registrar(char *nombre);

int darse_de_baja(char *nombre);

int conectar(char *nombre, char *ip, char *port);

int desconectar(char *nombre);

int enviar(char *emisor, char *receptor, char *mensaje, char *fichero, unsigned int *id_mensaje);

int ver_primer_mensaje(char *usuario, Mensaje *mensaje);

int eliminar_primer_mensaje(char *usuario);

int obtener_direccion_usuario(char *usuario, char *ip, char *puerto);

int users(char *nombre, char *usuarios, size_t capacidad, int *num_conectados);

#endif
