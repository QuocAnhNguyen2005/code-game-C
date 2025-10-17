#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winsock2.h>
#include <process.h>

#pragma comment(lib, "ws2_32.lib")

#define PORT 8888
#define BOARD_SIZE 3
#define MAX_PLAYERS 2

typedef struct {
    int board[BOARD_SIZE][BOARD_SIZE];
    int current_player;
    SOCKET player_sockets[MAX_PLAYERS];
    int game_over;
    int player_count;
} GameSession;

GameSession* create_game() {
    GameSession* game = (GameSession*)malloc(sizeof(GameSession));
    memset(game->board, 0, sizeof(game->board));
    game->current_player = 0;
    game->player_sockets[0] = INVALID_SOCKET;
    game->player_sockets[1] = INVALID_SOCKET;
    game->game_over = 0;
    game->player_count = 0;
    return game;
}

int check_winner(GameSession* game) {
    int board[BOARD_SIZE][BOARD_SIZE];
    memcpy(board, game->board, sizeof(board));

    for (int i = 0; i < BOARD_SIZE; i++) {
        if (board[i][0] == board[i][1] && board[i][1] == board[i][2] && board[i][0] != 0)
            return board[i][0];
        if (board[0][i] == board[1][i] && board[1][i] == board[2][i] && board[0][i] != 0)
            return board[0][i];
    }

    if (board[0][0] == board[1][1] && board[1][1] == board[2][2] && board[0][0] != 0)
        return board[0][0];
    if (board[0][2] == board[1][1] && board[1][1] == board[2][0] && board[0][2] != 0)
        return board[0][2];

    // Check for draw
    for (int i = 0; i < BOARD_SIZE; i++) {
        for (int j = 0; j < BOARD_SIZE; j++) {
            if (board[i][j] == 0) return 0; // Game still ongoing
        }
    }
    return -1; // Draw
}

void send_board(GameSession* game, SOCKET player_socket) {
    char buffer[1024];
    sprintf(buffer, "BOARD:%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
            game->board[0][0], game->board[0][1], game->board[0][2],
            game->board[1][0], game->board[1][1], game->board[1][2],
            game->board[2][0], game->board[2][1], game->board[2][2]);
    send(player_socket, buffer, strlen(buffer), 0);
}

void broadcast(GameSession* game, const char* message) {
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (game->player_sockets[i] != INVALID_SOCKET) {
            send(game->player_sockets[i], message, strlen(message), 0);
        }
    }
}

unsigned __stdcall client_handler(void* data) {
    GameSession* game = (GameSession*)data;
    SOCKET client_socket = INVALID_SOCKET;
    int player_id = -1;

    // Assign player ID
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (game->player_sockets[i] == INVALID_SOCKET) {
            player_id = i;
            game->player_sockets[i] = client_socket;
            game->player_count++;
            break;
        }
    }

    if (player_id == -1) {
        send(client_socket, "FULL\n", 5, 0);
        closesocket(client_socket);
        return 0;
    }

    char assign_msg[32];
    sprintf(assign_msg, "ASSIGN:%d\n", player_id);
    send(client_socket, assign_msg, strlen(assign_msg), 0);

    printf("Player %d connected\n", player_id);

    // If both players connected, start the game
    if (game->player_count == MAX_PLAYERS) {
        broadcast(game, "START\n");
        send_board(game, game->player_sockets[0]);
        send_board(game, game->player_sockets[1]);
    }

    char buffer[1024];
    while (!game->game_over) {
        int bytes_received = recv(client_socket, buffer, sizeof(buffer) - 1, 0);
        if (bytes_received <= 0) break;

        buffer[bytes_received] = '\0';

        if (strncmp(buffer, "MOVE:", 5) == 0) {
            if (player_id != game->current_player) {
                send(client_socket, "NOT_YOUR_TURN\n", 14, 0);
                continue;
            }

            int x, y;
            sscanf(buffer + 5, "%d,%d", &x, &y);

            if (x < 0 || x >= BOARD_SIZE || y < 0 || y >= BOARD_SIZE || game->board[x][y] != 0) {
                send(client_socket, "INVALID_MOVE\n", 13, 0);
                continue;
            }

            game->board[x][y] = player_id + 1;

            int winner = check_winner(game);
            if (winner > 0) {
                game->game_over = 1;
                char msg[64];
                sprintf(msg, "WINNER:%d\n", winner);
                broadcast(game, msg);
                printf("Player %d won the game!\n", winner - 1);
            } else if (winner == -1) {
                game->game_over = 1;
                broadcast(game, "DRAW\n");
                printf("Game ended in draw!\n");
            } else {
                game->current_player = 1 - game->current_player;
                broadcast(game, "CONTINUE\n");
                send_board(game, game->player_sockets[0]);
                send_board(game, game->player_sockets[1]);
            }
        }
    }

    // Cleanup
    printf("Player %d disconnected\n", player_id);
    game->player_sockets[player_id] = INVALID_SOCKET;
    game->player_count--;
    closesocket(client_socket);

    if (game->player_count == 0) {
        free(game);
    }

    return 0;
}

unsigned __stdcall game_session_handler(void* data) {
    SOCKET server_socket = *(SOCKET*)data;
    GameSession* game = create_game();

    printf("New game session started\n");

    while (game->player_count < MAX_PLAYERS && !game->game_over) {
        SOCKET client_socket = accept(server_socket, NULL, NULL);
        if (client_socket == INVALID_SOCKET) {
            printf("Accept failed: %d\n", WSAGetLastError());
            continue;
        }

        // Assign to current game session
        for (int i = 0; i < MAX_PLAYERS; i++) {
            if (game->player_sockets[i] == INVALID_SOCKET) {
                game->player_sockets[i] = client_socket;
                game->player_count++;
                _beginthreadex(NULL, 0, client_handler, game, 0, NULL);
                break;
            }
        }
    }

    return 0;
}

int main(int argc, char* argv[]) {
    WSADATA wsa;
    SOCKET server_socket;
    struct sockaddr_in server_addr;
    int multi_threaded = 0;

    if (argc > 1 && strcmp(argv[1], "-multi") == 0) {
        multi_threaded = 1;
        printf("Multi-threaded mode - supporting multiple game sessions\n");
    } else {
        printf("Single-threaded mode - one game at a time\n");
    }

    // Initialize Winsock
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        printf("WSAStartup failed: %d\n", WSAGetLastError());
        return 1;
    }

    // Create socket
    server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket == INVALID_SOCKET) {
        printf("Socket creation failed: %d\n", WSAGetLastError());
        WSACleanup();
        return 1;
    }

    // Setup server address
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(PORT);

    // Bind
    if (bind(server_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) == SOCKET_ERROR) {
        printf("Bind failed: %d\n", WSAGetLastError());
        closesocket(server_socket);
        WSACleanup();
        return 1;
    }

    // Listen
    if (listen(server_socket, SOMAXCONN) == SOCKET_ERROR) {
        printf("Listen failed: %d\n", WSAGetLastError());
        closesocket(server_socket);
        WSACleanup();
        return 1;
    }

    printf("Server listening on port %d\n", PORT);

    if (multi_threaded) {
        // Multi-threaded: create new game session for each pair of players
        while (1) {
            _beginthreadex(NULL, 0, game_session_handler, &server_socket, 0, NULL);
            Sleep(100); // Prevent creating too many threads too quickly
        }
    } else {
        // Single-threaded: one game session
        GameSession* game = create_game();

        while (1) {
            SOCKET client_socket = accept(server_socket, NULL, NULL);
            if (client_socket == INVALID_SOCKET) {
                printf("Accept failed: %d\n", WSAGetLastError());
                continue;
            }

            printf("New client connected\n");

            // Assign player ID
            int player_id = -1;
            for (int i = 0; i < MAX_PLAYERS; i++) {
                if (game->player_sockets[i] == INVALID_SOCKET) {
                    player_id = i;
                    game->player_sockets[i] = client_socket;
                    game->player_count++;
                    break;
                }
            }

            if (player_id == -1) {
                send(client_socket, "FULL\n", 5, 0);
                closesocket(client_socket);
                continue;
            }

            char assign_msg[32];
            sprintf(assign_msg, "ASSIGN:%d\n", player_id);
            send(client_socket, assign_msg, strlen(assign_msg), 0);

            printf("Player %d connected\n", player_id);

            // Start game if both players connected
            if (game->player_count == MAX_PLAYERS) {
                broadcast(game, "START\n");
                send_board(game, game->player_sockets[0]);
                send_board(game, game->player_sockets[1]);
            }

            _beginthreadex(NULL, 0, client_handler, game, 0, NULL);
        }
    }

    closesocket(server_socket);
    WSACleanup();
    return 0;
}