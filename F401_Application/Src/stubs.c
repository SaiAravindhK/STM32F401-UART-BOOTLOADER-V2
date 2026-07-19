/*
 * stubs.c
 *
 * Minimal dummy stubs to satisfy the C Standard Library (libc) linker
 * requirements and silence nosys warnings.
 * These ensure no OS-level I/O or dynamic memory bloat is included in the
 * bare-metal binary.
 */

#include <sys/stat.h>

/* Deny all dynamic memory allocation attempts */
void *_sbrk(int incr) {
    return (void *)-1;
}

/* Deny all standard I/O write attempts (printf, etc.) */
int _write(int file, char *ptr, int len) {
    return -1;
}

/* Deny all standard I/O read attempts (scanf, etc.) */
int _read(int file, char *ptr, int len) {
    return -1;
}

/* Dummy file system close */
int _close(int file) {
    return -1;
}

/* Dummy file system seek */
int _lseek(int file, int ptr, int dir) {
    return 0;
}

/* Dummy file system status */
int _fstat(int file, struct stat *st) {
    st->st_mode = S_IFCHR;
    return 0;
}

/* Tell the library we are interacting with a terminal */
int _isatty(int file) {
    return 1;
}
