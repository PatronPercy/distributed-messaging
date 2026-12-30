#!/bin/sh
# Ejecuta todos los procesos en esta máquina y muestra una conversación breve.
set -e
work=$(mktemp -d)
trap 'kill $(jobs -p) 2>/dev/null || true; rm -rf "$work"' EXIT
mkdir "$work/ana" "$work/bruno"
echo "Cifras del trimestre (ficticias)" > "$work/ana/informe.txt"

rpcbind 2>/dev/null || true
./build/log_server > "$work/rpc.log" &
python3 normalizer/normalizer_service.py > /dev/null 2>&1 &
sleep 2
LOG_RPC_IP=127.0.0.1 ./build/server -p 5000 > "$work/server.log" &
sleep 1

{
    echo "register bruno"; sleep 3
    echo "connect bruno"; sleep 2
    echo "getfile ana informe.txt $work/bruno/copia.txt"; sleep 1
    echo "getfile ana /etc/passwd $work/bruno/robado.txt"; sleep 1
    echo "quit"
} | python3 client/cli.py --share "$work/bruno" > "$work/bruno.log" &
bruno=$!
{
    sleep 1; echo "register ana"; echo "connect ana"
    echo "send bruno hola      soy    ana"
    echo "sendattach bruno informe.txt te paso el informe"; sleep 7
    echo "quit"
} | python3 client/cli.py --share "$work/ana" > "$work/ana.log"
wait $bruno

for name in ana bruno rpc; do
    printf '\n--- %s ---\n' "$name"
    sed 's/^\(> \)*//' "$work/$name.log"
done
printf '\n--- archivo descargado ---\n'
cat "$work/bruno/copia.txt"
