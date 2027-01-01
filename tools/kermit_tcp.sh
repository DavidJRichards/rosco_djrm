#!/usr/bin/env bash
HOST="${1:-192.168.1.100}"
PORT="${2:-23}"

trap 'echo ""; echo "Exiting TCP Kermit."; exit 0' INT TERM

echo "Connecting TCP C-Kermit to $HOST:$PORT (Ctrl+\ C to drop to prompt, Ctrl+C to quit)..."
while true; do
    kermit -C "\
set network type tcp/ip, \
set host $HOST $PORT, \
set telopt refuse, \
set parity none, \
set flow-control none, \
set exit on-disconnect off, \
set send packet-length 4095, \
set receive packet-length 4095, \
set window 1, \
set retry limit 10, \
set send timeout 3, \
set receive timeout 5, \
set file names literal, \
connect"
    RC=$?
    [ $RC -eq 130 ] && exit 0
    echo ""
    echo "[TCP disconnected — reconnecting to $HOST:$PORT in 1s (press Ctrl+C now to quit)...]"
    sleep 1
done
