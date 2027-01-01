#!/usr/bin/env bash
PORT="${1:-/dev/cu.usbserial-2130}"
BAUD="${2:-115200}"

echo "Starting resilient C-Kermit console on $PORT @ $BAUD (Ctrl+C twice quickly to quit)..."
while true; do
    if [ -e "$PORT" ]; then
        kermit -C "\
set line $PORT, \
set speed $BAUD, \
set carrier-watch off, \
set flow-control none, \
set parity none, \
set stop-bits 1, \
set exit on-disconnect off, \
set send packet-length 4095, \
set receive packet-length 4095, \
set window 1, \
set retry limit 10, \
set send timeout 3, \
set receive timeout 5, \
set file names literal, \
connect"
        echo "[kermit exited/disconnected — reconnecting in 1s (Ctrl+C to exit)...]"
    else
        echo "[waiting for $PORT...]"
    fi
    sleep 1
done
