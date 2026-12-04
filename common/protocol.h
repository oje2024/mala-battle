
#ifndef MALA_BATTLE_PROTOCOL_H
#define MALA_BATTLE_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

// Protocol version
#define MALA_PROTOCOL_VERSION 2

// Maximum message sizes
#define MAX_MESSAGE_SIZE 2048
#define MAX_PAYLOAD_SIZE 1800

// Message types
typedef enum {
    MSG_JOIN = 1,
    MSG_WELCOME = 2,
    MSG_GAME_START = 3,
    MSG_QUESTION = 4,
    MSG_ANSWER = 5,
    MSG_RESULT = 6,
    MSG_SCORE_UPDATE = 7,
    MSG_EVENT_START = 8,
    MSG_ROUND_END = 9,
    MSG_GAME_END = 10,
    MSG_ERROR = 11,

    // Malatang ingredient submission
    MSG_INGREDIENT_SUBMIT = 12,
    MSG_INGREDIENT_RESULT = 13,

    // Game control
    MSG_READY = 15,
    MSG_SHIFT_START = 16,
    MSG_SHIFT_END = 17,
    MSG_MINIGAME_END = 18,
    MSG_START_REQUEST = 19,  // Lobby: request early start
    MSG_LOBBY_STATE = 20, // Lobby information
    MSG_TIMER_SYNC = 21, // Timer information
    MSG_CUSTOMER_REACTION = 22

} MessageType;

// Game types
typedef enum {
    GAME_MALATANG_KO = 1,
    GAME_MALATANG_EN = 2,
    GAME_GUOBAOROU = 3,
    GAME_CHINESE = 4,
    GAME_COMPLAINT = 5

} GameType;

// Business shifts
typedef enum {
    SHIFT_LOBBY = 0,
    SHIFT_OPEN = 1,
    SHIFT_MIDDLE = 2,
    SHIFT_CLOSE = 3
} GameShift;

// Shared message structure
typedef struct {
    MessageType type;

    // 0: Lobby
    // 1: Open
    // 2: Middle
    // 3: Close
    int round;

    // Unique ID for each mini-game
    uint32_t game_id;

    // UTF-8 message data
    char payload[MAX_PAYLOAD_SIZE];

} Message;

// Buffer for fragmented TCP messages
typedef struct {
    unsigned char data[MAX_MESSAGE_SIZE * 2];
    size_t used;

} ProtocolReader;

// Send one complete message
int protocol_send(int socket_fd, const Message *message);

// Receive one complete message
int protocol_recv(int socket_fd, Message *message);

// Encode a message for network transmission
int protocol_encode(
    const Message *message,
    unsigned char *out,
    size_t capacity,
    size_t *out_length
);

// Initialize receiving buffer
void protocol_reader_init(ProtocolReader *reader);

// Append received data to buffer
int protocol_reader_append(
    ProtocolReader *reader,
    const void *data,
    size_t size
);

// Extract complete message from buffer
int protocol_reader_next(
    ProtocolReader *reader,
    Message *message
);

#endif
