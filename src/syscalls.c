// newlib syscall stubs needed by Lua's os.remove() / os.rename().
// The C library has no file system here (the SD card is accessed through the
// "fs" module), so both always fail. SDK 2.2 took these from nosys.specs,
// which SDK 2.3 no longer links. Weak, so that an SDK version can override them.
#include <errno.h>

__attribute__((weak)) int _unlink(const char *path) {
    (void)path;
    errno = ENOSYS;
    return -1;
}

__attribute__((weak)) int _link(const char *from, const char *to) {
    (void)from;
    (void)to;
    errno = ENOSYS;
    return -1;
}
