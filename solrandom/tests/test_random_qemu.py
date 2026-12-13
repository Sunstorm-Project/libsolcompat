"""Run with python3 -B tests/test_random_qemu.py from the repository root."""
import socket
import sys
import threading
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from solrandom_qemu import serve

host, guest = socket.socketpair()
worker = threading.Thread(target=serve, args=(host,), daemon=True)
worker.start()
with guest:
    guest.settimeout(3)
    with guest.makefile('rb') as reader:
        guest.sendall(b'wrong\n' + b'X' * 1024 + b'\nSSTR')
        guest.sendall(b'AND1\nSSTRAND1\n')
        frames = [reader.readline(69) for _ in range(2)]
        for frame in frames:
            assert frame.startswith(b'R1:') and frame.endswith(b'\n')
            assert len(frame) == 68
            assert len(bytes.fromhex(frame[3:-1].decode('ascii'))) == 32
        assert frames[0] != frames[1]
        guest.settimeout(0.2)
        try:
            guest.recv(1)
            raise AssertionError('unexpected extra reply or closed stream')
        except socket.timeout:
            pass
worker.join(timeout=2)
assert not worker.is_alive()
print('PASS: private host entropy channel')
