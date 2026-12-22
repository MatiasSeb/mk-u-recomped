// Windows stand-in for glibc's <execinfo.h> (prints addresses, resolve with llvm-addr2line).
#pragma once
int backtrace(void **buf, int n);
void backtrace_symbols_fd(void *const *buf, int n, int fd);
