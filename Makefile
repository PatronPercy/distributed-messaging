CC      ?= gcc
CFLAGS  ?= -O2 -g
WARN     = -Wall -Wextra
BUILD    = build
CPPFLAGS = -Iserver -I$(BUILD) $(shell pkg-config --cflags libtirpc)
LDLIBS   = -pthread $(shell pkg-config --libs libtirpc)
GEN      = $(BUILD)/log.h $(BUILD)/log_clnt.c $(BUILD)/log_svc.c $(BUILD)/log_xdr.c

all: $(BUILD)/server $(BUILD)/log_server

# El código ONC-RPC se genera a partir de la interfaz; no se guarda en el repositorio.
$(GEN) &: rpc/log.x
	mkdir -p $(BUILD) && cp rpc/log.x $(BUILD)/log.x && cd $(BUILD) && rm -f log.h log_*.c && rpcgen log.x

$(BUILD)/%.o: server/%.c $(BUILD)/log.h server/usuarios.h server/net_io.h
	$(CC) $(WARN) $(CFLAGS) $(CPPFLAGS) -pthread -c $< -o $@
$(BUILD)/log_server.o: rpc/log_server.c $(BUILD)/log.h
	$(CC) $(WARN) $(CFLAGS) $(CPPFLAGS) -c $< -o $@
$(BUILD)/log_%.o: $(BUILD)/log_%.c $(BUILD)/log.h
	$(CC) -w $(CFLAGS) $(CPPFLAGS) -c $< -o $@

$(BUILD)/server: $(addprefix $(BUILD)/,servidor.o usuarios.o net_io.o log_clnt.o log_xdr.o)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)
$(BUILD)/log_server: $(addprefix $(BUILD)/,log_server.o log_svc.o log_xdr.o)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

test: all
	python3 -m pytest -q tests

clean:
	rm -rf $(BUILD)

.PHONY: all test clean
