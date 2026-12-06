"""Read-only MC02 status monitor over UART (V1.5.0).

Link: PC -> USB-UART bridge -> MCU USART1 (PA9/PA10) at 115200 8N1.
Sources: --serial PORT, or --replay FILE (a previously recorded byte stream).
"""
import argparse
from contextlib import ExitStack
import csv
import json
from pathlib import Path
import time

from protocol import Decoder, Frame, STATUS, STATUS_REPLY, decode_status


def replay(stream, decoder):
    for chunk in iter(lambda: stream.read(4096), b""):
        for frame in decoder.feed(chunk, 0):
            if frame.kind == STATUS_REPLY:
                yield decode_status(frame)


def requests(read, write, decoder, samples, rate, raw=None):
    for i in range(samples):
        start = time.monotonic()
        sequence = i & 0xFFFF
        write(Frame(STATUS, sequence).encode())
        deadline = start + 2.0
        while time.monotonic() < deadline:
            data = read()
            if raw and data:
                raw.write(data)
            answers = list(decoder.feed(data, int(time.monotonic() * 1000)))
            reply = next((f for f in answers if f.kind == STATUS_REPLY and f.sequence == sequence), None)
            if reply is not None:
                yield decode_status(reply)
                break
        else:
            raise TimeoutError(f"No status response for sequence {sequence}")
        if i + 1 < samples:
            time.sleep(max(0.0, rate / 1000 - (time.monotonic() - start)))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    source = p.add_mutually_exclusive_group(required=True)
    source.add_argument("--serial", metavar="PORT")
    source.add_argument("--list-ports", action="store_true")
    source.add_argument("--replay", type=Path)
    p.add_argument("--baud", type=int, default=115200)
    p.add_argument("--samples", type=int, default=20)
    p.add_argument("--period-ms", type=int, default=50)
    p.add_argument("--csv", type=Path)
    p.add_argument("--record", type=Path, help="Capture inbound bytes for replay")
    args = p.parse_args()
    if args.samples < 1 or not 20 <= args.period_ms <= 1000:
        p.error("samples >= 1 and 20 <= period-ms <= 1000 required")
    active_paths = [path.resolve() for path in (args.replay, args.csv, args.record) if path]
    if len(set(active_paths)) != len(active_paths) or (args.replay and args.record):
        p.error("input and output paths must be distinct; --record requires a live source")

    decoder = Decoder()
    with ExitStack() as stack:
        if args.list_ports:
            from serial_link import list_ports
            for port in list_ports():
                print(port)
            return
        link = None
        if args.serial:
            from serial_link import SerialLink
            link = SerialLink(args.serial, args.baud)
            stack.callback(link.close)
        raw = stack.enter_context(args.record.open("xb")) if args.record else None
        if args.replay:
            results = replay(stack.enter_context(args.replay.open("rb")), decoder)
        else:
            results = requests(lambda: link.read(73), link.write, decoder, args.samples,
                               args.period_ms, raw)

        output = stack.enter_context(args.csv.open("x", encoding="utf-8", newline="")) if args.csv else None
        writer = None
        for row in results:
            print(json.dumps(row))
            if output:
                if writer is None:
                    writer = csv.DictWriter(output, fieldnames=sorted(row))
                    writer.writeheader()
                writer.writerow(row)


if __name__ == "__main__":
    main()
