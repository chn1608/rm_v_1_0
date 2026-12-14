"""Serial byte-stream transport (PySerial). V3.0: the PC link is UART only.

The board exposes USART1 on PA9 (TX) / PA10 (RX) at 115200 8N1; the USB-UART
bridge is the Damiao USB2CAN adapter running in its vendor UART passthrough
("serial window") mode, or any 3.3 V USB-TTL module.
"""
from __future__ import annotations

import threading

import serial


class SerialLink:
    """Minimal read/write transport matching the firmware's Transport."""

    def __init__(self, port: str, baud: int = 115200, timeout: float = 0.05) -> None:
        self._port = serial.Serial(port, baud, timeout=timeout, write_timeout=0.5)
        # The status worker and the remote-control buttons both write; pyserial
        # does not serialise concurrent writes for us.
        self._write_lock = threading.Lock()

    def write(self, payload: bytes) -> int:
        with self._write_lock:
            return self._port.write(payload)

    def read(self, capacity: int = 64) -> bytes:
        waiting = self._port.in_waiting
        if waiting == 0:
            data = self._port.read(1)
            return data
        return self._port.read(min(waiting, capacity))

    def close(self) -> None:
        self._port.close()


def list_ports() -> list[str]:
    from serial.tools import list_ports as ports
    return [p.device for p in sorted(ports.comports())]
