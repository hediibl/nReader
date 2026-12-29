#include "outputs.h"

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <network.h>
#include <ogc/lwp_watchdog.h>

#include "config.h"

#define CHUNK_SIZE 4096

static u32 elapsed(u64 start) {
    return diff_sec(start, gettime());
}

static s32 set_blocking(s32 sock, bool blocking) {
    u32 enabled = !blocking;
    return net_ioctl(sock, FIONBIO, &enabled);
}

static bool wait_ready(s32 sock, u32 events) {
    struct pollsd poll = {.socket = sock, .events = events};
    return net_poll(&poll, 1, HTTP_TIMEOUT * 1000) != 0;
}

static s32 connect_socket(s32 sock, struct sockaddr_in *server) {
    s32 ret = set_blocking(sock, false);
    if (ret < 0)
        return ret;
    u64 start = gettime();
    while (true) {
        ret = net_connect(sock, (struct sockaddr *)server, sizeof(*server));
        if (ret >= 0 || ret == -EISCONN)
            return set_blocking(sock, true);
        if (ret != -EINPROGRESS && ret != -EALREADY && ret != -EAGAIN)
            return ret;
        if (elapsed(start) >= HTTP_TIMEOUT)
            return -ETIMEDOUT;
        usleep(50 * 1000);
    }
}

static s32 send_all(s32 sock, const char *data, size_t size) {
    while (size > 0) {
        if (!wait_ready(sock, POLLOUT))
            return -ETIMEDOUT;
        s32 ret = net_send(sock, data, size < CHUNK_SIZE ? size : CHUNK_SIZE, 0);
        if (ret <= 0)
            return ret < 0 ? ret : -EPIPE;
        data += ret;
        size -= ret;
    }
    return 0;
}

static s32 receive_status(s32 sock) {
    char start_line[64] = "";
    size_t length = 0;
    char buffer[1024];
    s32 ret;

    do {
        if (!wait_ready(sock, POLLIN)) {
            ret = -ETIMEDOUT;
            break;
        }
        ret = net_recv(sock, buffer, sizeof(buffer), 0);
        if (ret > 0) {
            size_t copied = sizeof(start_line) - 1 - length;
            if (copied > (size_t)ret)
                copied = ret;
            memcpy(start_line + length, buffer, copied);
            length += copied;
        }
    } while (ret > 0);

    int status;
    if (sscanf(start_line, "HTTP/%*d.%*d %d", &status) == 1)
        return status;
    return ret < 0 ? ret : -EPROTO;
}

static s32 post(s32 sock, const document_t *document) {
    char header[256];
    int length = snprintf(header, sizeof(header),
                          "POST " HTTP_PATH " HTTP/1.1\r\n"
                          "Host: " HTTP_HOST "\r\n"
                          "Content-Type: application/json\r\n"
                          "Content-Length: %u\r\n"
                          "Connection: close\r\n"
                          "\r\n",
                          document->size);
    if (length >= (int)sizeof(header))
        return -EMSGSIZE;

    s32 ret = send_all(sock, header, length);
    if (ret >= 0)
        ret = send_all(sock, document->data, document->size);
    if (ret >= 0)
        ret = receive_status(sock);
    return ret;
}

void http_write(const document_t *document, s32 slot) {
    char ip[16] = "";
    s32 ret = if_config(ip, NULL, NULL, true, 20);
    if (ret < 0) {
        printf("failed (network: %d)", ret);
        return;
    }

    struct hostent *host = net_gethostbyname(HTTP_HOST);
    if (!host || !host->h_addr_list[0]) {
        printf("failed (cannot resolve " HTTP_HOST ")");
        return;
    }
    struct sockaddr_in server = {
        .sin_family = AF_INET,
        .sin_port = htons(HTTP_PORT),
    };
    memcpy(&server.sin_addr, host->h_addr_list[0], sizeof(server.sin_addr));

    s32 sock = net_socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    if (sock < 0) {
        printf("failed (socket: %d)", sock);
        return;
    }
    ret = connect_socket(sock, &server);
    if (ret < 0) {
        printf("failed (connect: %d)", ret);
    } else {
        ret = post(sock, document);
        if (ret < 0)
            printf("failed (request: %d)", ret);
        else if (ret < 200 || ret > 299)
            printf("failed (" HTTP_HOST " answered %d)", ret);
        else
            printf(HTTP_HOST " answered %d", ret);
    }
    net_close(sock);
}
