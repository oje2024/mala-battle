"""Step 3 integration test: uses the existing v2 7-word wire format."""
import socket
import struct
import subprocess
import time

PORT = 19193
MAGIC = 0x4D414C41


def receive_exact(sock, size):
    data = b""
    while len(data) < size:
        part = sock.recv(size - len(data))
        if not part:
            raise AssertionError("connection closed unexpectedly")
        data += part
    return data


def receive(sock):
    size = struct.unpack("!I", receive_exact(sock, 4))[0]
    raw = receive_exact(sock, size)
    magic, version, msg_type, round_id, game_id, n = struct.unpack("!6I", raw[:24])
    assert (magic, version, game_id) == (MAGIC, 2, 0)
    assert n == len(raw[24:])
    return msg_type, round_id, raw[24:].decode("utf-8")


def send(sock, msg_type, payload=""):
    data = payload.encode("utf-8")
    sock.sendall(struct.pack("!7I", 24 + len(data), MAGIC, 2,
                             msg_type, 0, 0, len(data)) + data)


def connect_and_join():
    sock = socket.create_connection(("127.0.0.1", PORT), timeout=2)
    send(sock, 1)
    welcome = receive(sock)
    assert welcome[0] == 2, welcome
    return sock


def scenario(server_path, clients, manual):
    proc = subprocess.Popen([server_path, str(PORT)],
                            stdout=subprocess.DEVNULL,
                            stderr=subprocess.PIPE)
    sock_list = []
    try:
        time.sleep(0.1)
        for _ in range(clients):
            sock_list.append(connect_and_join())
        # On three clients, two READYs don't start automatically.
        send(sock_list[0], 15, "READY")
        assert receive(sock_list[0]) == (15, 0, "READY_OK")
        send(sock_list[1], 15, "READY")
        assert receive(sock_list[1]) == (15, 0, "READY_OK")
        if manual:
            send(sock_list[0], 19, "START")
        # With two clients, all READY auto-starts.
        for s in sock_list:
            got = receive(s)
            assert got[0] == 16 and got[1] == 1, got
            assert got[2] == "OPEN|PLAYERS=1,2", got
        print(f"{'MANUAL' if manual else 'AUTO'} start passed:", clients, "connected")
        extra = socket.create_connection(("127.0.0.1", PORT), timeout=2)
        try:
            assert receive(extra) == (11, 0, "GAME_ALREADY_STARTED")
        finally:
            extra.close()
    finally:
        for s in sock_list:
            s.close()
        proc.terminate()
        proc.wait(timeout=3)


if __name__ == "__main__":
    import sys
    binary = sys.argv[1] if len(sys.argv) > 1 else "./build/mala_server"
    scenario(binary, 2, False)
    scenario(binary, 3, True)
    print("STEP 3 TESTS PASSED")
