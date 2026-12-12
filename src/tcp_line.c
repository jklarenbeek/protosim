/* Interactive UART0 for Bramble on Windows. The simulator polls a single
   loopback client. File replay and capture bypass Winsock altogether. */
#include <winsock2.h>
#include <stdio.h>
#include "sim.h"
#include "pty_line.h"

static SOCKET listener = INVALID_SOCKET, client = INVALID_SOCKET;

static void disconnect_client(void) {
  if (client != INVALID_SOCKET) closesocket(client);
  client = INVALID_SOCKET;
}

void pty_line_close(void) {
  disconnect_client();
  if (listener != INVALID_SOCKET) closesocket(listener);
  listener = INVALID_SOCKET;
  WSACleanup();
}

static int accept_client(void) {
  if (client != INVALID_SOCKET) return 1;
  client = accept(listener, NULL, NULL);
  if (client == INVALID_SOCKET) return 0;
  u_long nonblocking = 1;
  if (ioctlsocket(client, FIONBIO, &nonblocking)) {
    disconnect_client();
    return 0;
  }
  return 1;
}

int pty_line_open(char uart) {
  WSADATA data;
  int err = WSAStartup(MAKEWORD(2, 2), &data);
  if (err) {
    fprintf(stderr, "ERROR: WSAStartup failed (%d)\n", err);
    return -1;
  }
  listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (listener == INVALID_SOCKET) goto fail;

  struct sockaddr_in addr = {0};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  int port;
  for (port = 4000; port < 4010; ++port) {
    addr.sin_port = htons((u_short)port);
    if (!bind(listener, (struct sockaddr *)&addr, sizeof(addr))) break;
    if (WSAGetLastError() != WSAEADDRINUSE) goto fail;
  }
  if (port == 4010 || listen(listener, 1)) goto fail;
  printf("uart_com_init listening on TCP 127.0.0.1:%d\n", port);
  if (opt_wait_tcp) {
    printf("[TCP] Waiting for client to connect to port %d...\n", port);
    if (!accept_client()) goto fail;
  }
  u_long nonblocking = 1;
  if (ioctlsocket(listener, FIONBIO, &nonblocking)) goto fail;
  return 0;

fail:
  fprintf(stderr, "ERROR: UART%c TCP setup failed (%d)\n", uart, WSAGetLastError());
  pty_line_close();
  return -1;
}

int pty_line_read(uint8_t *byte) {
  if (!accept_client()) return 0;
  int n = recv(client, (char *)byte, 1, 0);
  if (n == 1) return 1;
  if (!n || WSAGetLastError() != WSAEWOULDBLOCK) disconnect_client();
  return 0;
}

void pty_line_write(uint8_t byte) {
  if (!accept_client()) return;
  /* Like the PTY, a slow or disconnected terminal cannot stall the CPU. */
  if (send(client, (const char *)&byte, 1, 0) == SOCKET_ERROR && WSAGetLastError() != WSAEWOULDBLOCK)
    disconnect_client();
}
