#pragma once
#include <fcntl.h>
#include <unistd.h>
#include <string.h>

// A power cut during extraction may leave the file in place. Restart
// only a file marked by this writer. A finished file has its own magic.
#define SFA_PENDING "SFA2-partial-v1"
static inline int SfaCreateCache(const char *path)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd >= 0) return fd;
    fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    char marker[sizeof SFA_PENDING];
    int ours = read(fd, marker, sizeof marker) == sizeof marker &&
               !memcmp(marker, SFA_PENDING, sizeof marker);
    close(fd);
    return ours ? open(path, O_WRONLY | O_TRUNC) : -1;
}
