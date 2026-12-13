"""Start a foreground sun4m QEMU with a dedicated, private second serial port."""
import os
import signal
import socket
import subprocess
import sys
import threading
import time


def serve(port):
    # A socketpair has no listening address, filesystem entry or seed log.
    with port:
        data = b""
        while True:
            part = port.recv(256)
            if not part:
                return
            data += part
            while b"\n" in data:
                line, data = data.split(b"\n", 1)
                if line == b"SSTRAND1":
                    reply = b"R1:" + os.urandom(32).hex().encode("ascii") + b"\n"
                    # Pace the emulated Z8530 receiver.
                    for byte in reply:
                        port.sendall(bytes([byte]))
                        time.sleep(0.004)
            if len(data) > 128:
                data = b""


def launch(cmd, **kwargs):
    if cmd.count("-serial") != 1 or "-daemonize" in cmd:
        raise ValueError("provide exactly one console -serial and run in foreground")
    host, guest = socket.socketpair()
    with guest:
        fd = guest.fileno()
        args = cmd + ["-chardev", f"socket,id=sstrand,fd={fd}",
                      "-serial", "chardev:sstrand"]
        child = subprocess.Popen(args, pass_fds=(fd,), **kwargs)
    threading.Thread(target=serve, args=(host,), daemon=True).start()
    return child


if __name__ == "__main__":
    child = launch(sys.argv[1:])
    for signum in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP):
        signal.signal(signum, lambda sig, frame: child.send_signal(sig))
    sys.exit(child.wait())
