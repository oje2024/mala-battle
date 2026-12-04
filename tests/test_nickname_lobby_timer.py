"""Integration test for nickname/LOBBY_STATE and timer messages.

Run: python3 tests/test_nickname_lobby_timer.py ./build/mala_server
Starts a local server on a temporarily reserved TCP port.
"""
import os
import socket
import struct
import subprocess
import sys
import time

SERVER_BIN = sys.argv[1] if len(sys.argv) > 1 else './build/mala_server'


def send(sock, typ, payload='', rnd=0, gid=0):
    body = payload.encode('utf-8')
    sock.sendall(struct.pack('!7I', 24 + len(body), 0x4D414C41,
                             2, typ, rnd, gid, len(body)) + body)


def recv(sock):
    def exact(count):
        out = b''
        while len(out) < count:
            packet = sock.recv(count - len(out))
            if not packet:
                raise AssertionError('Server disconnected unexpectedly')
            out += packet
        return out

    (length,) = struct.unpack('!I', exact(4))
    data = exact(length)
    magic, version, typ, rnd, gid, payload_len = struct.unpack('!6I', data[:24])
    assert magic == 0x4D414C41 and version == 2
    assert payload_len == len(data[24:])
    return typ, rnd, gid, data[24:].decode('utf-8')


def assert_msg(sock, typ, payload):
    response = recv(sock)
    assert response[0] == typ and response[3] == payload, (response, typ, payload)


with socket.socket() as reserved:
    reserved.bind(('127.0.0.1', 0))
    port = reserved.getsockname()[1]

server = subprocess.Popen([SERVER_BIN, str(port)],
                          stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                          env={**os.environ, 'MALA_TEST_GAME': 'CHINESE'})
clients = []


def connect():
    s = socket.create_connection(('127.0.0.1', port), timeout=5)
    s.settimeout(3)
    clients.append(s)
    return s


try:
    time.sleep(0.15)
    p1 = connect()
    send(p1, 1, '마라탕장인')
    assert_msg(p1, 2, 'PLAYER_ID=1')
    assert_msg(p1, 20, 'LOBBY|COUNT=1|PLAYERS=1:마라탕장인:0')

    p2 = connect()
    send(p2, 1, '꿔바로우고수')
    assert_msg(p2, 2, 'PLAYER_ID=2')
    state = 'LOBBY|COUNT=2|PLAYERS=1:마라탕장인:0,2:꿔바로우고수:0'
    assert_msg(p1, 20, state)
    assert_msg(p2, 20, state)

    p3 = connect()
    send(p3, 1, '마라탕장인')
    assert_msg(p3, 11, 'NICKNAME_TAKEN')
    send(p3, 1, 'bad:name')
    assert_msg(p3, 11, 'INVALID_NICKNAME')
    send(p3, 1, '안녕하세요안녕하세요안녕')  # > 31 bytes
    assert_msg(p3, 11, 'INVALID_NICKNAME')
    send(p3, 1, '숙주')
    assert_msg(p3, 2, 'PLAYER_ID=3')
    state = 'LOBBY|COUNT=3|PLAYERS=1:마라탕장인:0,2:꿔바로우고수:0,3:숙주:0'
    for s in (p1, p2, p3):
        assert_msg(s, 20, state)

    send(p1, 15, 'READY')
    assert_msg(p1, 15, 'READY_OK')
    state = 'LOBBY|COUNT=3|PLAYERS=1:마라탕장인:1,2:꿔바로우고수:0,3:숙주:0'
    for s in (p1, p2, p3):
        assert_msg(s, 20, state)

    p2.close()
    clients.remove(p2)
    state = 'LOBBY|COUNT=2|PLAYERS=1:마라탕장인:1,3:숙주:0'
    assert_msg(p1, 20, state)
    assert_msg(p3, 20, state)

    p2 = connect()
    send(p2, 1, '')  # Legacy empty JOIN -> Player2
    assert_msg(p2, 2, 'PLAYER_ID=2')
    state = 'LOBBY|COUNT=3|PLAYERS=1:마라탕장인:1,2:Player2:0,3:숙주:0'
    for s in (p1, p2, p3):
        assert_msg(s, 20, state)
    send(p2, 15, 'READY')
    assert_msg(p2, 15, 'READY_OK')
    state = 'LOBBY|COUNT=3|PLAYERS=1:마라탕장인:1,2:Player2:1,3:숙주:0'
    for s in (p1, p2, p3):
        assert_msg(s, 20, state)
    send(p3, 15, 'READY')
    assert_msg(p3, 15, 'READY_OK')
    state = 'LOBBY|COUNT=3|PLAYERS=1:마라탕장인:1,2:Player2:1,3:숙주:1'
    for s in (p1, p2, p3):
        assert_msg(s, 20, state)
    for s in (p1, p2, p3):
        messages = [recv(s) for _ in range(5)]
        assert [m[0] for m in messages] == [16, 21, 3, 4, 21], messages
        assert messages[1][3].startswith('PHASE=SHIFT|REMAINING_MS='), messages
        assert messages[4][3].startswith('PHASE=MINIGAME|REMAINING_MS='), messages
    print('PASS nickname validation, duplicate, join/rejoin, lobby READY, timers')
finally:
    for sock in clients:
        sock.close()
    server.terminate()
    try:
        server.wait(timeout=3)
    except subprocess.TimeoutExpired:
        server.kill()
        server.wait(timeout=3)
