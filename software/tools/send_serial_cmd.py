#!/usr/bin/env python3
import sys
import time
import serial

def main() -> None:
    if len(sys.argv) < 3:
        print("Usage: send_serial_cmd.py <port> <cmd> [char_delay_ms] [baud]")
        sys.exit(1)

    port = sys.argv[1]
    cmd = sys.argv[2]
    delay_s = (float(sys.argv[3]) / 1000.0) if len(sys.argv) > 3 else 0.005
    baud = int(sys.argv[4]) if len(sys.argv) > 4 else 115200

    with serial.Serial(port, baudrate=baud, timeout=0.2) as ser:
        ser.reset_input_buffer()
        for ch in cmd + "\r":
            ser.write(ch.encode("ascii"))
            ser.flush()
            time.sleep(delay_s)

if __name__ == "__main__":
    main()
