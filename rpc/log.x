const MAX_CADENA = 255;

typedef string t_cadena<MAX_CADENA>;

/* Estructura para operaciones simples (REGISTER, CONNECT, etc.) */
struct arg_log {
    t_cadena nombre;
    t_cadena operacion;
};

/* Estructura para SENDATTACH (incluye el nombre del fichero) */
struct arg_log_attach {
    t_cadena nombre;
    t_cadena operacion;
    t_cadena fichero;
};

program LOG_PROG {
    version LOG_VER {
        int log_op(arg_log) = 1;
        int log_attach(arg_log_attach) = 2;
    } = 1;
} = 0x20000099;
