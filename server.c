/*
 * server.c
 * Pure C HTTP server on port 8080 (supports Windows Winsock & Linux/macOS POSIX).
 *
 * Routes:
 *   GET /                                -> Serves index.html
 *   GET /api/route?start=X&severity=Y    -> Returns JSON from hospital_logic.c
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hospital_logic.h"

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    typedef SOCKET socket_t;
    #define CLOSE_SOCKET(s) closesocket(s)
#else
    #include <unistd.h>
    #include <arpa/inet.h>
    #include <sys/socket.h>
    #include <netinet/in.h>
    typedef int socket_t;
    #define INVALID_SOCKET -1
    #define SOCKET_ERROR -1
    #define CLOSE_SOCKET(s) close(s)
#endif

#define PORT 8080
#define REQ_BUF_SIZE 4096
#define RESP_BUF_SIZE 32768

/*
 * Sends an HTTP response with the given status, content type, and body.
 */
static void send_http_response(socket_t client, const char *status, const char *contentType, const char *body, int bodyLen) {
    char header[512];
    int headerLen = snprintf(
        header, sizeof(header),
        "HTTP/1.1 %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %d\r\n"
        "Connection: close\r\n"
        "\r\n",
        status, contentType, bodyLen
    );

    send(client, header, headerLen, 0);
    if (bodyLen > 0) {
        send(client, body, bodyLen, 0);
    }
}

/*
 * Reads index.html from disk and sends it to the browser.
 */
static void handle_index(socket_t client) {
    FILE *fp = fopen("index.html", "rb");
    if (!fp) {
        const char *msg = "<h1>404 - index.html not found</h1><p>Make sure index.html is in the same folder as the server.</p>";
        send_http_response(client, "404 Not Found", "text/html", msg, (int)strlen(msg));
        return;
    }

    fseek(fp, 0, SEEK_END);
    long fileSize = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    char *html = (char *)malloc((size_t)fileSize + 1);
    if (!html) {
        fclose(fp);
        const char *err = "500 Internal Server Error";
        send_http_response(client, "500 Internal Server Error", "text/plain", err, (int)strlen(err));
        return;
    }

    size_t bytesRead = fread(html, 1, (size_t)fileSize, fp);
    html[bytesRead] = '\0';
    fclose(fp);

    send_http_response(client, "200 OK", "text/html; charset=UTF-8", html, (int)bytesRead);
    free(html);
}

/*
 * Parses ?lat=X&lon=Y&severity=Z and returns the JSON priority + route response.
 */
static void handle_api_route(socket_t client, const char *query) {
    double user_lat = 12.9716;
    double user_lon = 77.5946;
    int severity = 2;

    const char *latPtr = strstr(query, "lat=");
    if (latPtr) {
        user_lat = atof(latPtr + 4);
    }
    const char *lonPtr = strstr(query, "lon=");
    if (lonPtr) {
        user_lon = atof(lonPtr + 4);
    }
    const char *sevPtr = strstr(query, "severity=");
    if (sevPtr) {
        severity = atoi(sevPtr + 9);
    }
    if (severity < 1 || severity > 3) {
        severity = 2;
    }

    Hospital hospitals[MAX_HOSPITALS];
    int count = 0;
    init_hospitals(hospitals, &count);
    score_hospitals(hospitals, count, user_lat, user_lon, severity);
    sort_hospitals_by_priority(hospitals, count);

    char jsonBuf[RESP_BUF_SIZE];
    build_route_json(jsonBuf, sizeof(jsonBuf), user_lat, user_lon, severity, hospitals, count);
    send_http_response(client, "200 OK", "application/json", jsonBuf, (int)strlen(jsonBuf));
}

int main(void) {
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        printf("WSAStartup failed.\n");
        return 1;
    }
#endif

    socket_t serverSock = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSock == INVALID_SOCKET) {
        printf("Failed to create socket.\n");
        return 1;
    }

    int opt = 1;
    setsockopt(serverSock, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(PORT);

    if (bind(serverSock, (struct sockaddr *)&addr, sizeof(addr)) == SOCKET_ERROR) {
        printf("Bind failed on port %d.\n", PORT);
        CLOSE_SOCKET(serverSock);
        return 1;
    }

    if (listen(serverSock, 10) == SOCKET_ERROR) {
        printf("Listen failed.\n");
        CLOSE_SOCKET(serverSock);
        return 1;
    }

    printf("=====================================================\n");
    printf("  Hospital Prioritization & Route Mapper (C Server)  \n");
    printf("  Running at: http://localhost:%d                    \n", PORT);
    printf("  Press Ctrl+C to stop.                              \n");
    printf("=====================================================\n");

    while (1) {
        struct sockaddr_in clientAddr;
        socklen_t clientLen = sizeof(clientAddr);
        socket_t client = accept(serverSock, (struct sockaddr *)&clientAddr, &clientLen);
        if (client == INVALID_SOCKET) {
            continue;
        }

        char req[REQ_BUF_SIZE];
        int received = recv(client, req, sizeof(req) - 1, 0);
        if (received > 0) {
            req[received] = '\0';

            if (strncmp(req, "GET /api/route", 14) == 0) {
                handle_api_route(client, req);
            } else if (strncmp(req, "GET / ", 6) == 0 || strncmp(req, "GET /index.html", 15) == 0) {
                handle_index(client);
            } else {
                const char *notFound = "404 Not Found";
                send_http_response(client, "404 Not Found", "text/plain", notFound, (int)strlen(notFound));
            }
        }

        CLOSE_SOCKET(client);
    }

    CLOSE_SOCKET(serverSock);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
