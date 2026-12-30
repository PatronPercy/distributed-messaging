#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <stdint.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <rpc/rpc.h>
#include "usuarios.h"
#include "log.h"
#include "net_io.h"

#define TIMEOUT_SEGUNDOS 5

pthread_mutex_t mutex;
pthread_mutex_t mutex_envios;
pthread_cond_t cond;
int no_copiado = 1;

/* Dirección del servidor RPC de log (NULL si no está configurado) */
char *log_rpc_ip = NULL;

/* Envía una operación al servidor RPC de log */
void log_operacion(char *nombre, char *operacion) {
    CLIENT *clnt;
    arg_log args;
    int *resultado;

    if (log_rpc_ip == NULL) {
        return;
    }

    clnt = clnt_create(log_rpc_ip, LOG_PROG, LOG_VER, "tcp");
    if (clnt == NULL) {
        return;
    }

    args.nombre = nombre;
    args.operacion = operacion;
    resultado = log_op_1(&args, clnt);
    clnt_destroy(clnt);
    (void)resultado;
}

/* Envía una operación SENDATTACH al servidor RPC de log */
void log_operacion_attach(char *nombre, char *operacion, char *fichero) {
    CLIENT *clnt;
    arg_log_attach args;
    int *resultado;

    if (log_rpc_ip == NULL) {
        return;
    }

    clnt = clnt_create(log_rpc_ip, LOG_PROG, LOG_VER, "tcp");
    if (clnt == NULL) {
        return;
    }

    args.nombre = nombre;
    args.operacion = operacion;
    args.fichero = fichero;
    resultado = log_attach_1(&args, clnt);
    clnt_destroy(clnt);
    (void)resultado;
}

typedef struct DatosCliente {
    int socket_cliente;
    struct sockaddr_in client_addr;
} DatosCliente;

/* Función encargada de enviar un ACK de mensaje */
void enviar_ack_mensaje(Mensaje *msg) {
    int socket_envio;
    char buffer[32];
    char ip_usuario[INET_ADDRSTRLEN];
    char puerto_usuario[6];
    struct sockaddr_in client_ip;

    if (obtener_direccion_usuario(msg->emisor, ip_usuario, puerto_usuario) != 0) {
        return;
    }

    socket_envio = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_envio == -1) {
        return;
    }

    memset(&client_ip, 0, sizeof(client_ip));
    client_ip.sin_family = AF_INET;
    inet_pton(AF_INET, ip_usuario, &client_ip.sin_addr);
    client_ip.sin_port = htons((uint16_t)atoi(puerto_usuario));
    /* Un cliente que no responde no puede bloquear las entregas a los demás */
    set_timeouts(socket_envio, TIMEOUT_SEGUNDOS);

    if (connect(socket_envio, (struct sockaddr *)&client_ip, sizeof(client_ip)) == -1) {
        close(socket_envio);
        desconectar(msg->emisor);
        return;
    }

    snprintf(buffer, sizeof(buffer), "%u", msg->id_mensaje);
    if (msg->fichero_adjunto[0] != '\0') {
        write_all(socket_envio, "SEND MESS ATTACH ACK", strlen("SEND MESS ATTACH ACK") + 1);
        write_all(socket_envio, buffer, strlen(buffer) + 1);
        write_all(socket_envio, msg->fichero_adjunto, strlen(msg->fichero_adjunto) + 1);
    }
    else {
        write_all(socket_envio, "SEND MESS ACK", strlen("SEND MESS ACK") + 1);
        write_all(socket_envio, buffer, strlen(buffer) + 1);
    }

    close(socket_envio);
}

/* Función encargada de entregar los mensajes pendientes a un usuario */
void entregar_mensajes_pendientes(char *nombre_usuario) {
    int socket_envio;
    char buffer[32];
    char ip_usuario[INET_ADDRSTRLEN];
    char puerto_usuario[6];
    Mensaje msg;
    struct sockaddr_in client_ip;

    /* Se bloquea el mutex de envíos para evitar que se modifique la lista de mensajes pendientes mientras se están entregando */
    pthread_mutex_lock(&mutex_envios);
    while (ver_primer_mensaje(nombre_usuario, &msg) == 0) {
        if (obtener_direccion_usuario(msg.receptor, ip_usuario, puerto_usuario) != 0) {
            break;
        }

        /* Se crea un socket para enviar el mensaje al usuario */
        socket_envio = socket(AF_INET, SOCK_STREAM, 0);
        if (socket_envio == -1) {
            break;
        }

        /* Se establece la dirección del usuario al que se le va a enviar el mensaje */
        memset(&client_ip, 0, sizeof(client_ip));
        client_ip.sin_family = AF_INET;
        inet_pton(AF_INET, ip_usuario, &client_ip.sin_addr);
        client_ip.sin_port = htons((uint16_t)atoi(puerto_usuario));
        /* Un cliente que no responde no puede bloquear las entregas a los demás */
        set_timeouts(socket_envio, TIMEOUT_SEGUNDOS);

        if (connect(socket_envio, (struct sockaddr *)&client_ip, sizeof(client_ip)) == -1) {
            close(socket_envio);
            desconectar(msg.receptor);
            break;
        }

        /* Se envía el mensaje al usuario */
        snprintf(buffer, sizeof(buffer), "%u", msg.id_mensaje);
        if (msg.fichero_adjunto[0] != '\0') {
            if (write_all(socket_envio, "SEND MESSAGE ATTACH", strlen("SEND MESSAGE ATTACH") + 1) == -1 ||
                write_all(socket_envio, msg.emisor, strlen(msg.emisor) + 1) == -1 ||
                write_all(socket_envio, buffer, strlen(buffer) + 1) == -1 ||
                write_all(socket_envio, msg.contenido, strlen(msg.contenido) + 1) == -1 ||
                write_all(socket_envio, msg.fichero_adjunto, strlen(msg.fichero_adjunto) + 1) == -1) {
                close(socket_envio);
                desconectar(msg.receptor);
                break;
            }
        }
        /* Si el mensaje no tiene fichero adjunto, se envía sin el campo de fichero adjunto */
        else {
            if (write_all(socket_envio, "SEND MESSAGE", strlen("SEND MESSAGE") + 1) == -1 ||
                write_all(socket_envio, msg.emisor, strlen(msg.emisor) + 1) == -1 ||
                write_all(socket_envio, buffer, strlen(buffer) + 1) == -1 ||
                write_all(socket_envio, msg.contenido, strlen(msg.contenido) + 1) == -1) {
                close(socket_envio);
                desconectar(msg.receptor);
                break;
            }
        }

        /* Se cierra el socket de envío y se elimina el mensaje de la lista de mensajes pendientes */
        close(socket_envio);
        eliminar_primer_mensaje(msg.receptor);
        if (msg.fichero_adjunto[0] != '\0') {
            printf("s>SENDATTACH MESSAGE %u FROM %s TO %s\n", msg.id_mensaje, msg.emisor, msg.receptor);
        }
        else {
            printf("s>SEND MESSAGE %u FROM %s TO %s\n", msg.id_mensaje, msg.emisor, msg.receptor);
        }

        enviar_ack_mensaje(&msg);
    }
    pthread_mutex_unlock(&mutex_envios);
}

/* Comprueba que el puerto es un número entre 1024 y 65535 */
int puerto_valido(const char *puerto) {
    char *fin;
    long valor;

    if (puerto[0] < '0' || puerto[0] > '9') {
        return 0;
    }
    valor = strtol(puerto, &fin, 10);
    return *fin == '\0' && valor >= 1024 && valor <= 65535;
}

/* Función encargada de atender las peticiones de los clientes */
void *atender_peticiones(void *arg) {
    /* Se copian los datos del cliente a variables locales para evitar problemas de concurrencia con otros hilos */
    DatosCliente datos_cliente;
    int socket_cliente;
    char buffer[32];
    char operacion[256];
    char nombre_usuario[256];
    char nombre_destino[256];
    char mensaje[256];
    char nombre_fichero[256];
    char puerto[6];
    char ip_cliente[INET_ADDRSTRLEN];
    char ip_usuario[INET_ADDRSTRLEN];
    char puerto_usuario[6];
    char usuarios_conectados[65536];
    char usuarios_copia[65536];
    char *token;
    int resultado;
    int num_conectados;
    unsigned char codigo;
    unsigned int id_mensaje;
    
    /* Se bloquea el mutex para evitar problemas de concurrencia */
    pthread_mutex_lock(&mutex);
    datos_cliente = *(DatosCliente *)arg;
    socket_cliente = datos_cliente.socket_cliente;
    no_copiado = 0;
    pthread_cond_signal(&cond);
    pthread_mutex_unlock(&mutex);

    /* Un cliente que se conecta y no envía nada no retiene el hilo para siempre */
    set_timeouts(socket_cliente, TIMEOUT_SEGUNDOS);

    /* Se obtiene la dirección IP del cliente */
    if (inet_ntop(AF_INET, &datos_cliente.client_addr.sin_addr, ip_cliente, sizeof(ip_cliente)) == NULL) {
        close(socket_cliente);
        pthread_exit(NULL);
    }

    /* Se lee la operación que el cliente quiere realizar */
    if (read_field(socket_cliente, operacion, sizeof(operacion)) <= 0) {
        close(socket_cliente);
        pthread_exit(NULL);
    }

    /* Se atiende la operación solicitada por el cliente */
    if (strcmp(operacion, "REGISTER") == 0) {
        if (read_field(socket_cliente, nombre_usuario, sizeof(nombre_usuario)) <= 0) {
            close(socket_cliente);
            pthread_exit(NULL);
        }

        /* Se registra la operación en el servidor RPC de log (si está configurado) */
        log_operacion(nombre_usuario, "REGISTER");
        resultado = registrar(nombre_usuario);
        codigo = (unsigned char)resultado;
        write_all(socket_cliente, (char *)&codigo, 1);
        close(socket_cliente);

        if (resultado == 0) {
            printf("s>REGISTER %s OK\n", nombre_usuario);
        }
        else {
            printf("s>REGISTER %s FAIL\n", nombre_usuario);
        }

        pthread_exit(NULL);
    }
    /* Proceso de unregister */
    else if (strcmp(operacion, "UNREGISTER") == 0) {
        if (read_field(socket_cliente, nombre_usuario, sizeof(nombre_usuario)) <= 0) {
            close(socket_cliente);
            pthread_exit(NULL);
        }

        log_operacion(nombre_usuario, "UNREGISTER");
        resultado = darse_de_baja(nombre_usuario);
        codigo = (unsigned char)resultado;
        write_all(socket_cliente, (char *)&codigo, 1);
        close(socket_cliente);

        if (resultado == 0) {
            printf("s>UNREGISTER %s OK\n", nombre_usuario);
        }
        else {
            printf("s>UNREGISTER %s FAIL\n", nombre_usuario);
        }

        pthread_exit(NULL);
    }
    /* Proceso de connect */
    else if (strcmp(operacion, "CONNECT") == 0) {
        if (read_field(socket_cliente, nombre_usuario, sizeof(nombre_usuario)) <= 0) {
            close(socket_cliente);
            pthread_exit(NULL);
        }
        if (read_field(socket_cliente, ip_usuario, sizeof(ip_usuario)) <= 0) {
            close(socket_cliente);
            pthread_exit(NULL);
        }
        if (read_field(socket_cliente, puerto, sizeof(puerto)) <= 0) {
            close(socket_cliente);
            pthread_exit(NULL);
        }

        log_operacion(nombre_usuario, "CONNECT");
        /* Las entregas se abren hacia esta dirección: solo se acepta la del propio
           cliente, para que nadie dirija el servidor contra terceros */
        if (strcmp(ip_usuario, ip_cliente) != 0 || !puerto_valido(puerto)) {
            resultado = 3;
        }
        else {
            resultado = conectar(nombre_usuario, ip_usuario, puerto);
        }
        codigo = (unsigned char)resultado;
        write_all(socket_cliente, (char *)&codigo, 1);
        close(socket_cliente);

        if (resultado == 0) {
            printf("s>CONNECT %s OK\n", nombre_usuario);
            entregar_mensajes_pendientes(nombre_usuario);
        }
        else {
            printf("s>CONNECT %s FAIL\n", nombre_usuario);
        }

        pthread_exit(NULL);
    }
    /* Proceso de disconnect */
    else if (strcmp(operacion, "DISCONNECT") == 0) {
        if (read_field(socket_cliente, nombre_usuario, sizeof(nombre_usuario)) <= 0) {
            close(socket_cliente);
            pthread_exit(NULL);
        }

        log_operacion(nombre_usuario, "DISCONNECT");
        resultado = desconectar(nombre_usuario);

        codigo = (unsigned char)resultado;
        write_all(socket_cliente, (char *)&codigo, 1);
        close(socket_cliente);

        if (resultado == 0) {
            printf("s>DISCONNECT %s OK\n", nombre_usuario);
        }
        else {
            printf("s>DISCONNECT %s FAIL\n", nombre_usuario);
        }

        pthread_exit(NULL);
    }
    /* Proceso de enviar mensaje */
    else if (strcmp(operacion, "SEND") == 0) {
        if (read_field(socket_cliente, nombre_usuario, sizeof(nombre_usuario)) <= 0) {
            close(socket_cliente);
            pthread_exit(NULL);
        }
        if (read_field(socket_cliente, nombre_destino, sizeof(nombre_destino)) <= 0) {
            close(socket_cliente);
            pthread_exit(NULL);
        }
        if (read_field(socket_cliente, mensaje, sizeof(mensaje)) <= 0) {
            close(socket_cliente);
            pthread_exit(NULL);
        }

        /* Se registra la operación en el servidor RPC de log */
        log_operacion(nombre_usuario, "SEND");
        resultado = enviar(nombre_usuario, nombre_destino, mensaje, "", &id_mensaje);
        codigo = (unsigned char)resultado;
        if (write_all(socket_cliente, (char *)&codigo, 1) == -1) {
            close(socket_cliente);
            pthread_exit(NULL);
        }

        if (resultado == 0) {
            snprintf(buffer, sizeof(buffer), "%u", id_mensaje);
            if (write_all(socket_cliente, buffer, strlen(buffer) + 1) == -1) {
                close(socket_cliente);
                pthread_exit(NULL);
            }
        }

        close(socket_cliente);

        if (resultado == 0) {
            if (obtener_direccion_usuario(nombre_destino, ip_usuario, puerto_usuario) == 0) {
                entregar_mensajes_pendientes(nombre_destino);
            }
            else {
                printf("s>MESSAGE %u FROM %s TO %s STORED\n", id_mensaje, nombre_usuario, nombre_destino);
            }
        }

        pthread_exit(NULL);
    }
    /* Proceso de enviar mensaje con adjunto */
    else if (strcmp(operacion, "SENDATTACH") == 0) {
        if (read_field(socket_cliente, nombre_usuario, sizeof(nombre_usuario)) <= 0) {
            close(socket_cliente);
            pthread_exit(NULL);
        }
        if (read_field(socket_cliente, nombre_destino, sizeof(nombre_destino)) <= 0) {
            close(socket_cliente);
            pthread_exit(NULL);
        }
        if (read_field(socket_cliente, mensaje, sizeof(mensaje)) <= 0) {
            close(socket_cliente);
            pthread_exit(NULL);
        }
        if (read_field(socket_cliente, nombre_fichero, sizeof(nombre_fichero)) <= 0) {
            close(socket_cliente);
            pthread_exit(NULL);
        }
        /* Se registra la operación en el servidor RPC de log (si está configurado) */
        log_operacion_attach(nombre_usuario, "SENDATTACH", nombre_fichero);
        resultado = enviar(nombre_usuario, nombre_destino, mensaje, nombre_fichero, &id_mensaje);
        codigo = (unsigned char)resultado;
        if (write_all(socket_cliente, (char *)&codigo, 1) == -1) {
            close(socket_cliente);
            pthread_exit(NULL);
        }

        if (resultado == 0) {
            snprintf(buffer, sizeof(buffer), "%u", id_mensaje);
            if (write_all(socket_cliente, buffer, strlen(buffer) + 1) == -1) {
                close(socket_cliente);
                pthread_exit(NULL);
            }
        }

        close(socket_cliente);

        if (resultado == 0) {
            if (obtener_direccion_usuario(nombre_destino, ip_usuario, puerto_usuario) == 0) {
                entregar_mensajes_pendientes(nombre_destino);
            }
            else {
                printf("s>SENDATTACH MESSAGE %u FROM %s TO %s STORED\n", id_mensaje, nombre_usuario, nombre_destino);
            }
        }

        pthread_exit(NULL);
    }
    /* Proceso de obtener usuarios conectados */
    else if (strcmp(operacion, "USERS") == 0) {
        /* El cliente envía su nombre de usuario */
        if (read_field(socket_cliente, nombre_usuario, sizeof(nombre_usuario)) <= 0) {
            close(socket_cliente);
            pthread_exit(NULL);
        }

        log_operacion(nombre_usuario, "USERS");
        resultado = users(nombre_usuario, usuarios_conectados, sizeof(usuarios_conectados), &num_conectados);
        codigo = (unsigned char)resultado;
        if (write_all(socket_cliente, (char *)&codigo, 1) == -1) {
            close(socket_cliente);
            pthread_exit(NULL);
        }

        if (resultado == 0) {
            snprintf(buffer, sizeof(buffer), "%d", num_conectados);
            if (write_all(socket_cliente, buffer, strlen(buffer) + 1) == -1) {
                close(socket_cliente);
                pthread_exit(NULL);
            }

            strcpy(usuarios_copia, usuarios_conectados);
            token = strtok(usuarios_copia, "\n");
            while (token != NULL) {
                if (write_all(socket_cliente, token, strlen(token) + 1) == -1) {
                    close(socket_cliente);
                    pthread_exit(NULL);
                }
                token = strtok(NULL, "\n");
            }
        }
        /* Se cierra el socket después de enviar la lista de usuarios conectados */
        close(socket_cliente);

        if (resultado == 0) {
            printf("s>CONNECTEDUSERS OK\n");
        }
        else {
            printf("s>CONNECTEDUSERS FAIL\n");
        }

        pthread_exit(NULL);
    }
    close(socket_cliente);
    pthread_exit(NULL);
}

int main(int argc, char **argv) {
    /* Estructura para almacenar los datos del cliente que se pasan a los hilos */
    DatosCliente datos_cliente;
    struct sockaddr_in server_ip;
    int socket_servidor;
    int socket_cliente;
    int puerto;
    int opcion = 1;
    socklen_t tam_direccion;
    pthread_t hilo;

    /* Se comprueba que se han pasado los argumentos necesarios */
    if (argc != 3) {
        return 1;
    }
    if (strcmp(argv[1], "-p") != 0) {
        return 1;
    }

    if (!puerto_valido(argv[2])) {
        fprintf(stderr, "El puerto debe estar entre 1024 y 65535\n");
        return 1;
    }
    puerto = atoi(argv[2]);
    setvbuf(stdout, NULL, _IOLBF, 0);

    /* Leer la dirección del servidor RPC si está configurada */
    log_rpc_ip = getenv("LOG_RPC_IP");

    pthread_mutex_init(&mutex, NULL);
    pthread_mutex_init(&mutex_envios, NULL);
    pthread_cond_init(&cond, NULL);

    if ((socket_servidor = socket(AF_INET, SOCK_STREAM, 0)) == -1) {
        return -1;
    }

    setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEADDR, &opcion, sizeof(opcion));

    memset(&server_ip, 0, sizeof(server_ip));
    server_ip.sin_family = AF_INET;
    server_ip.sin_addr.s_addr = INADDR_ANY;
    server_ip.sin_port = htons(puerto);

    /* Bind */
    if (bind(socket_servidor, (struct sockaddr *)&server_ip, sizeof(server_ip)) == -1) {
        close(socket_servidor);
        return -1;
    }

    /* Listen */
    if (listen(socket_servidor, 10) == -1) {
        close(socket_servidor);
        return -1;
    }

    /* Se muestra un mensaje indicando que el servidor se ha iniciado correctamente */
    printf("s>init server %s:%s\n", inet_ntoa(server_ip.sin_addr), argv[2]);

    /* Bucle principal del servidor para aceptar conexiones entrantes */
    while (1) {
        printf("s>\n");

        tam_direccion = sizeof(datos_cliente.client_addr);
        if ((socket_cliente = accept(socket_servidor, (struct sockaddr *)&datos_cliente.client_addr, &tam_direccion)) == -1) {
            /* Un fallo al aceptar una conexión no debe parar el servicio */
            perror("accept");
            usleep(10000);
            continue;
        }

        datos_cliente.socket_cliente = socket_cliente;
        
        pthread_mutex_lock(&mutex);
        /* Se crea un hilo para atender las peticiones del cliente */
        if (pthread_create(&hilo, NULL, atender_peticiones, &datos_cliente)) {
            pthread_mutex_unlock(&mutex);
            close(socket_cliente);
            continue;
        }

        /* Se espera a que el hilo haya copiado los datos del cliente a variables locales antes de continuar con la siguiente iteración del bucle */
        while (no_copiado == 1) {
            pthread_cond_wait(&cond, &mutex);
        }
        no_copiado = 1;
        pthread_cond_broadcast(&cond);
        pthread_mutex_unlock(&mutex);

        pthread_detach(hilo);
    }

    /* Se cierra el socket del servidor y se destruyen los mutex y la variable de condición antes de finalizar el programa */
    close(socket_servidor);
    pthread_mutex_destroy(&mutex);
    pthread_mutex_destroy(&mutex_envios);
    pthread_cond_destroy(&cond);

    return 0;
}
