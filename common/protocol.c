
#include "protocol.h"

#include <arpa/inet.h>
#include <errno.h>
#include <limits.h>
#include <string.h>
#include <sys/socket.h>

#define WIRE_MAGIC 0x4D414C41U
#define WIRE_WORDS 7U
#define WIRE_HEADER_SIZE (WIRE_WORDS * 4U)
#define WIRE_BODY_HEADER_SIZE (WIRE_HEADER_SIZE - 4U)

// Check valid message type
static int valid_type(MessageType type) {
    switch (type) {
        case MSG_JOIN:
        case MSG_WELCOME:
        case MSG_GAME_START:
        case MSG_QUESTION:
        case MSG_ANSWER:
        case MSG_RESULT:
        case MSG_SCORE_UPDATE:
        case MSG_EVENT_START:
        case MSG_ROUND_END:
        case MSG_GAME_END:
        case MSG_ERROR:
        case MSG_INGREDIENT_SUBMIT:
        case MSG_INGREDIENT_RESULT:
        case MSG_READY:
        case MSG_SHIFT_START:
        case MSG_SHIFT_END:
        case MSG_MINIGAME_END:
        case MSG_START_REQUEST:
        case MSG_LOBBY_STATE:
        case MSG_TIMER_SYNC:
        case MSG_CUSTOMER_REACTION:
            return 1;

        default:
            return 0;
    }
}

// Safe string length calculation
static size_t bounded_length(
    const char *str,
    size_t max_length
) {
    size_t n = 0;

    while (n < max_length && str[n] != '\0') {
        ++n;
    }

    return n;
}

// Convert integer into network byte order
static void write_word(
    unsigned char *dest,
    uint32_t value
) {
    uint32_t network = htonl(value);
    memcpy(dest, &network, sizeof(network));
}

// Read integer from network bytes
static uint32_t read_word(
    const unsigned char *src
) {
    uint32_t network;
    memcpy(&network, src, sizeof(network));

    return ntohl(network);
}

// Encode one complete message
int protocol_encode(
    const Message *message,
    unsigned char *out,
    size_t capacity,
    size_t *out_length
) {
    if (!message || !out || !out_length ||
        !valid_type(message->type) ||
        message->round < 0) {

        errno = EINVAL;
        return -1;
    }

    size_t text_length = bounded_length(
        message->payload,
        MAX_PAYLOAD_SIZE
    );

    if (text_length == MAX_PAYLOAD_SIZE ||
        text_length > MAX_MESSAGE_SIZE - WIRE_HEADER_SIZE ||
        capacity < WIRE_HEADER_SIZE + text_length) {

        errno = EMSGSIZE;
        return -1;
    }

    write_word(
        out + 0,
        (uint32_t)(WIRE_BODY_HEADER_SIZE + text_length)
    );

    write_word(out + 4, WIRE_MAGIC);
    write_word(out + 8, MALA_PROTOCOL_VERSION);
    write_word(out + 12, (uint32_t)message->type);
    write_word(out + 16, (uint32_t)message->round);
    write_word(out + 20, message->game_id);
    write_word(out + 24, (uint32_t)text_length);

    memcpy(
        out + WIRE_HEADER_SIZE,
        message->payload,
        text_length
    );

    *out_length = WIRE_HEADER_SIZE + text_length;

    return 0;
}

// Decode one complete message
static int decode_frame(
    const unsigned char *frame,
    size_t frame_size,
    Message *message
) {
    if (!frame || !message ||
        frame_size < WIRE_HEADER_SIZE) {

        errno = EPROTO;
        return -1;
    }

    uint32_t body_size = read_word(frame + 0);
    uint32_t magic = read_word(frame + 4);
    uint32_t version = read_word(frame + 8);
    uint32_t type = read_word(frame + 12);
    uint32_t round = read_word(frame + 16);
    uint32_t game_id = read_word(frame + 20);
    uint32_t text_size = read_word(frame + 24);

    if (body_size != frame_size - 4U ||
        magic != WIRE_MAGIC ||
        version != MALA_PROTOCOL_VERSION ||
        !valid_type((MessageType)type) ||
        round > INT_MAX ||
        text_size >= MAX_PAYLOAD_SIZE ||
        text_size != frame_size - WIRE_HEADER_SIZE ||
        memchr(
            frame + WIRE_HEADER_SIZE,
            '\0',
            text_size
        ) != NULL) {

        errno = EPROTO;
        return -1;
    }

    Message result = {0};

    result.type = (MessageType)type;
    result.round = (int)round;
    result.game_id = game_id;

    memcpy(
        result.payload,
        frame + WIRE_HEADER_SIZE,
        text_size
    );

    result.payload[text_size] = '\0';

    *message = result;

    return 0;
}

// Send all bytes
static int send_all(
    int fd,
    const unsigned char *data,
    size_t length
) {
    size_t sent = 0;

    while (sent < length) {
        ssize_t n = send(
            fd,
            data + sent,
            length - sent,
            MSG_NOSIGNAL
        );

        if (n > 0) {
            sent += (size_t)n;
        } else if (n == 0) {
            errno = EPIPE;
            return -1;
        } else if (errno != EINTR) {
            return -1;
        }
    }

    return 0;
}

// Receive an exact number of bytes
static int recv_all(
    int fd,
    unsigned char *data,
    size_t length,
    int eof_allowed
) {
    size_t received = 0;

    while (received < length) {
        ssize_t n = recv(
            fd,
            data + received,
            length - received,
            0
        );

        if (n > 0) {
            received += (size_t)n;
        } else if (n == 0) {
            if (received == 0 && eof_allowed) {
                return 0;
            }

            errno = ECONNRESET;
            return -1;
        } else if (errno != EINTR) {
            return -1;
        }
    }

    return 1;
}

// Send one complete message
int protocol_send(
    int socket_fd,
    const Message *message
) {
    unsigned char frame[MAX_MESSAGE_SIZE];
    size_t frame_length = 0;

    if (protocol_encode(
            message,
            frame,
            sizeof(frame),
            &frame_length
        ) < 0) {
        return -1;
    }

    return send_all(
        socket_fd,
        frame,
        frame_length
    ) == 0 ? 1 : -1;
}

// Receive one complete message
int protocol_recv(
    int socket_fd,
    Message *message
) {
    if (!message) {
        errno = EINVAL;
        return -1;
    }

    unsigned char frame[MAX_MESSAGE_SIZE];

    int rc = recv_all(
        socket_fd,
        frame,
        4,
        1
    );

    if (rc <= 0) {
        return rc;
    }

    uint32_t body_size = read_word(frame);

    if (body_size < WIRE_BODY_HEADER_SIZE ||
        body_size > MAX_MESSAGE_SIZE - 4U) {

        errno = EPROTO;
        return -1;
    }

    rc = recv_all(
        socket_fd,
        frame + 4,
        body_size,
        0
    );

    if (rc <= 0) {
        return -1;
    }

    return decode_frame(
        frame,
        (size_t)body_size + 4U,
        message
    ) == 0 ? 1 : -1;
}

// Initialize TCP receive buffer
void protocol_reader_init(
    ProtocolReader *reader
) {
    if (reader) {
        memset(reader, 0, sizeof(*reader));
    }
}

// Append TCP data to buffer
int protocol_reader_append(
    ProtocolReader *reader,
    const void *data,
    size_t size
) {
    if (!reader ||
        (!data && size > 0) ||
        reader->used > sizeof(reader->data)) {

        errno = EINVAL;
        return -1;
    }

    if (size > sizeof(reader->data) - reader->used) {
        errno = EMSGSIZE;
        return -1;
    }

    if (size > 0) {
        memcpy(
            reader->data + reader->used,
            data,
            size
        );
    }

    reader->used += size;

    return 0;
}

// Extract one complete message
int protocol_reader_next(
    ProtocolReader *reader,
    Message *message
) {
    if (!reader || !message ||
        reader->used > sizeof(reader->data)) {

        errno = EINVAL;
        return -1;
    }

    if (reader->used < 4) {
        return 0;
    }

    uint32_t body_size = read_word(reader->data);

    if (body_size < WIRE_BODY_HEADER_SIZE ||
        body_size > MAX_MESSAGE_SIZE - 4U) {

        errno = EPROTO;
        return -1;
    }

    size_t frame_length = 4U + (size_t)body_size;

    if (reader->used < frame_length) {
        return 0;
    }

    if (decode_frame(
            reader->data,
            frame_length,
            message
        ) < 0) {
        return -1;
    }

    reader->used -= frame_length;

    memmove(
        reader->data,
        reader->data + frame_length,
        reader->used
    );

    return 1;
}
