#ifndef NET_IO_H
#define NET_IO_H

#include <stddef.h>

/*
 * Lee en buf un campo terminado en NUL (capacity bytes, con el terminador
 * incluido). Devuelve su longitud, o -1 si se cierra la conexión, hay un error,
 * vence el plazo o el campo no cabe: un campo largo se rechaza, no se recorta.
 */
int read_field(int fd, char *buf, size_t capacity);

/* Escribe el buffer completo. Devuelve 0 si va bien y -1 si hay un error. */
int write_all(int fd, const void *data, size_t length);

/* Aplica el mismo plazo de recepción y de envío a un socket. */
int set_timeouts(int fd, int seconds);

#endif
