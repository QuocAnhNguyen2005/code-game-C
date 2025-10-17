#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winsock2.h>

#pragma comment(lib, "ws2_32.lib")

#define PORT 8888
#define BOARD_SIZE 3

int board[BOARD_SIZE][BOARD_SIZE];
int player_id;
int game_over = 0;
char player_symbols[2] = {'X', 'O'};

void print_board() {
    printf("\nCurrent Board:\n");
    printf("  0 1 2\n");
    for (int i = 0; i < BOARD_SIZE; i++) {
        printf("%d ", i);
        for (int j = 0; j < BOARD_SIZE; j++) {
            char c;
            if (board[i][j] == 0) c = '-';
            else if (board[i][j] == 1) c = 'X';
            else c = 'O';
            printf("%c ", c);
        }
        printf("\n");
    }
    printf("\n");
}

void update_board(char* data) {
    sscanf(data, "%d,%d,%d,%d,%d,%d,%d,%d,%d",
           &board[0][0], &board[0][1], &board[0][2],
           &board[1][0], &board[1][1], &board[1][2],
           &board[2][0], &board[2][1], &board[2][2]);
}

int main() {
    WSADATA wsa;
    SOCKET sock;
    struct sockaddr_in server_addr;
    char buffer[1024] = {0};
    char server_ip[16];

    printf("Enter server IP (127.0.0.1 for localhost): ");
    scanf("%s", server_ip);

    // Initialize Winsock
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        printf("WSAStartup failed: %d\n", WSAGetLastError());
        return 1;
    }

    // Create socket
    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock == INVALID_SOCKET) {
        printf("Socket creation failed: %d\n", WSAGetLastError());
        WSACleanup();
        return 1;
    }

    // Setup server address
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(PORT);
    server_addr.sin_addr.s_addr = inet_addr(server_ip);

    // Connect to server
    if (connect(sock, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        printf("Connection failed: %d\n", WSAGetLastError());
        closesocket(sock);
        WSACleanup();
        return 1;
    }

    printf("Connected to server\n");

    // Receive player assignment
    int bytes_received = recv(sock, buffer, sizeof(buffer) - 1, 0);
    if (bytes_received <= 0) {
        printf("Connection error\n");
        closesocket(sock);
        WSACleanup();
        return 1;
    }

    buffer[bytes_received] = '\0';

    if (strncmp(buffer, "ASSIGN:", 7) == 0) {
        player_id = atoi(buffer + 7);
        printf("You are Player %d (%c)\n", player_id, player_symbols[player_id]);
    } else if (strcmp(buffer, "FULL\n") == 0) {
        printf("Server is full. Try again later.\n");
        closesocket(sock);
        WSACleanup();
        return 1;
    } else {
        printf("Unexpected server response: %s\n", buffer);
        closesocket(sock);
        WSACleanup();
        return 1;
    }

    // Main game loop
    while (!game_over) {
        bytes_received = recv(sock, buffer, sizeof(buffer) - 1, 0);
        if (bytes_received <= 0) {
            printf("Connection lost\n");
            break;
        }

        buffer[bytes_received] = '\0';

        if (strncmp(buffer, "BOARD:", 6) == 0) {
            update_board(buffer + 6);
            print_board();

            if (strstr(buffer, "START") != NULL) {
                printf("Game started! You are %c\n", player_symbols[player_id]);
            }

            // Check if it's our turn
            printf("Waiting for server...\n");
        }
        else if (strcmp(buffer, "CONTINUE\n") == 0) {
            // Game continues, wait for board update
            continue;
        }
        else if (strncmp(buffer, "WINNER:", 7) == 0) {
            int winner = atoi(buffer + 7);
            if (winner == player_id + 1) {
                printf("Congratulations! You win!\n");
            } else {
                printf("Player %d wins!\n", winner - 1);
            }
            print_board();
            game_over = 1;
        }
        else if (strcmp(buffer, "DRAW\n") == 0) {
            printf("Game ended in a draw!\n");
            print_board();
            game_over = 1;
        }
        else if (strcmp(buffer, "NOT_YOUR_TURN\n") == 0) {
            printf("Not your turn. Waiting for other player...\n");
        }
        else if (strcmp(buffer, "INVALID_MOVE\n") == 0) {
            printf("Invalid move. Try again.\n");
        }

        // If it's our turn, make a move
        if (!game_over) {
            // Wait for board update to see current state
            bytes_received = recv(sock, buffer, sizeof(buffer) - 1, 0);
            if (bytes_received <= 0) break;

            buffer[bytes_received] = '\0';

            if (strncmp(buffer, "BOARD:", 6) == 0) {
                update_board(buffer + 6);
                print_board();

                printf("Your turn (%c). Enter row and column (0-2): ", player_symbols[player_id]);

                int x, y;
                scanf("%d %d", &x, &y);

                sprintf(buffer, "MOVE:%d,%d", x, y);
                send(sock, buffer, strlen(buffer), 0);
            }
        }
    }

    printf("Game over. Press any key to exit...\n");
    getchar();
    getchar();

    closesocket(sock);
    WSACleanup();
    return 0;
}