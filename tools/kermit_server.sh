#!/usr/bin/env bash
PORT="${1:-1649}"
DIR="${2:-$(cd "$(dirname "$0")/../software/dist/sdcard" 2>/dev/null && pwd || pwd)}"

trap 'echo ""; echo "Stopping Kermit server."; exit 0' INT TERM

echo "Starting resilient TCP Kermit server on port $PORT (serving $DIR)..."
echo "Press Ctrl+C to quit."

while true; do
    kermit -Y -C "\
cd \"$DIR\", \
set tcp reverse-dns-lookup off, \
set exit on-disconnect on, \
set exit warning off, \
set host *:$PORT /raw-socket, \
set file names literal, \
set send packet-length 4095, \
set receive packet-length 4095, \
set window 1, \
set retry limit 10, \
set send timeout 3, \
set receive timeout 5, \
enable all, \
server, \
exit"
    RC=$?
    [ $RC -eq 130 ] && exit 0
    echo "[Client disconnected / board rebooted — re-listening on port $PORT in 1s (Ctrl+C to quit)...]"
    sleep 1
done
