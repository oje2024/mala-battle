
#define _POSIX_C_SOURCE 200809L

#include "../common/protocol.h"
#include "../common/game_rules.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

// Test fragmented TCP messages
static void test_encode_and_fragmentation(void) {
    Message source = {0};
    Message received = {0};

    source.type = MSG_INGREDIENT_SUBMIT;
    source.round = SHIFT_OPEN;
    source.game_id = 7;

    strcpy(source.payload, "청경채");

    unsigned char bytes[MAX_MESSAGE_SIZE];
    size_t length = 0;

    assert(protocol_encode(
        &source,
        bytes,
        sizeof(bytes),
        &length
    ) == 0);

    ProtocolReader reader;
    protocol_reader_init(&reader);

    assert(protocol_reader_append(
        &reader,
        bytes,
        3
    ) == 0);

    assert(protocol_reader_next(
        &reader,
        &received
    ) == 0);

    assert(protocol_reader_append(
        &reader,
        bytes + 3,
        length - 3
    ) == 0);

    assert(protocol_reader_next(
        &reader,
        &received
    ) == 1);

    assert(received.type == MSG_INGREDIENT_SUBMIT);
    assert(received.round == SHIFT_OPEN);
    assert(received.game_id == 7);

    assert(strcmp(
        received.payload,
        "청경채"
    ) == 0);
}

// Test multiple messages in one buffer
static void test_combined_frames(void) {
    Message a = {0};
    Message b = {0};
    Message result = {0};

    a.type = MSG_QUESTION;
    a.round = SHIFT_MIDDLE;
    a.game_id = 12;

    strcpy(
        a.payload,
        "CHINESE|土豆,豆腐|감자,두부,버섯,배추"
    );

    b.type = MSG_MINIGAME_END;
    b.round = SHIFT_MIDDLE;
    b.game_id = 12;

    strcpy(b.payload, "WIN|1,3");

    unsigned char buf[MAX_MESSAGE_SIZE * 2U];

    size_t n1 = 0;
    size_t n2 = 0;

    assert(protocol_encode(
        &a,
        buf,
        sizeof(buf),
        &n1
    ) == 0);

    assert(protocol_encode(
        &b,
        buf + n1,
        sizeof(buf) - n1,
        &n2
    ) == 0);

    ProtocolReader reader;
    protocol_reader_init(&reader);

    assert(protocol_reader_append(
        &reader,
        buf,
        n1 + n2
    ) == 0);

    assert(protocol_reader_next(
        &reader,
        &result
    ) == 1);

    assert(result.type == MSG_QUESTION);

    assert(strcmp(
        result.payload,
        a.payload
    ) == 0);

    assert(protocol_reader_next(
        &reader,
        &result
    ) == 1);

    assert(result.type == MSG_MINIGAME_END);

    assert(strcmp(
        result.payload,
        "WIN|1,3"
    ) == 0);
}

// Test real socket send and receive
static void test_socketpair_roundtrip(void) {
    int fds[2];

    assert(socketpair(
        AF_UNIX,
        SOCK_STREAM,
        0,
        fds
    ) == 0);

    Message a = {0};
    Message b = {0};

    a.type = MSG_QUESTION;
    a.round = SHIFT_CLOSE;
    a.game_id = 23;

    strcpy(
        a.payload,
        "MALATANG_KO|청경채,푸주,청경채,소고기,분모자"
    );

    assert(protocol_send(fds[0], &a) == 1);
    assert(protocol_recv(fds[1], &b) == 1);

    assert(b.round == SHIFT_CLOSE);
    assert(b.game_id == 23);

    assert(strcmp(
        a.payload,
        b.payload
    ) == 0);

    close(fds[0]);

    assert(protocol_recv(fds[1], &b) == 0);

    close(fds[1]);
}

// Test corrupted message detection
static void test_invalid_frame(void) {
    Message a = {0};
    Message b = {0};

    a.type = MSG_READY;

    unsigned char bytes[MAX_MESSAGE_SIZE];
    size_t length = 0;

    assert(protocol_encode(
        &a,
        bytes,
        sizeof(bytes),
        &length
    ) == 0);

    // Corrupt network magic number
    bytes[7] ^= 1;

    ProtocolReader reader;
    protocol_reader_init(&reader);

    assert(protocol_reader_append(
        &reader,
        bytes,
        length
    ) == 0);

    assert(protocol_reader_next(
        &reader,
        &b
    ) == -1);
}

int main(void) {
    test_encode_and_fragmentation();
    test_combined_frames();
    test_socketpair_roundtrip();
    test_invalid_frame();

    puts(
        "PASS: protocol encoding, split/combined frames, UTF-8, sockets"
    );

    return 0;
}
