/**
 * @file        rex/core/socket_vita.cpp
 * @brief       rex::net socket helpers on the PS Vita
 *
 * Bejeweled 3 plays offline and the port opens no socket (xsocket's guest sockets are never created: no Xbox Live).
 * The Vita's sockets live in SceNet (sceNetSocketClose / sceNetIoctl are not POSIX close / ioctl), and loading that
 * module costs memory the game does not need, so both calls fail cleanly instead.
 */

#include <rex/net/socket.h>
#include <rex/platform.h>

static_assert(REX_PLATFORM_VITA, "This file is PS Vita-only");

#include <cerrno>

namespace rex::net {

int socket_close(SocketHandle /*handle*/) {
  errno = EBADF;
  return -1;
}

int socket_ioctl(SocketHandle /*handle*/, uint32_t /*cmd*/, uint8_t* /*arg*/) {
  errno = ENOSYS;
  return -1;
}

}  // namespace rex::net
