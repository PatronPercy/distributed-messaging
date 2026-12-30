#include <stdio.h>
#include "log.h"

/* Variable estática para el valor de retorno de los procedimientos */
static int resultado;

/* Registra por pantalla una operación simple de un usuario */
int *log_op_1_svc(arg_log *args, struct svc_req *rqstp) {
    (void)rqstp;
    printf("%s %s\n", args->nombre, args->operacion);
    fflush(stdout);
    resultado = 0;
    return &resultado;
}

/* Registra por pantalla una operación SENDATTACH con nombre de fichero */
int *log_attach_1_svc(arg_log_attach *args, struct svc_req *rqstp) {
    (void)rqstp;
    printf("%s %s %s\n", args->nombre, args->operacion, args->fichero);
    fflush(stdout);
    resultado = 0;
    return &resultado;
}
