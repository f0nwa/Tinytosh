#pragma once

#include <cerrno>
#include <cstddef>
#include <fcntl.h>
#include <sys/socket.h>

namespace PanelSocket {

// Настраиваем только соединение ответа панели. WebServer закроет его после ответа.
inline bool prepare(int fd) {
    if (fd < 0) return false;
    const int flags = fcntl(fd, F_GETFL, 0);
    return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

inline const char* describe(int code) {
    if (code == EAGAIN || code == EWOULDBLOCK) return "would_block";
    if (code == ENOBUFS) return "no_buffers";
    if (code == ENOMEM) return "no_memory";
    if (code == EINTR) return "interrupted";
    return code ? "other" : "none";
}

inline int writeSome(int fd, const char* data, size_t size, int* lastError = nullptr) {
    if (fd < 0) {
        if (lastError) *lastError = EBADF;
        return -1;
    }
    const int n = ::send(fd, data, size, MSG_DONTWAIT);
    if (lastError) *lastError = n < 0 ? errno : 0;
    if (n > 0) return n;
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR || errno == ENOBUFS)) return 0;
    return -1;
}

}  // namespace PanelSocket
