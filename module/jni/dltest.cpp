// DCFG Debug-only executable: test the same memfd/android_dlopen_ext path
// used by NeoZygisk. Do NOT call the module entry point from this process.
#include <android/dlext.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/memfd.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>

static bool write_all(int fd, const char *data, size_t length) {
    size_t done = 0;
    while (done < length) {
        ssize_t n = write(fd, data + done, length - done);
        if (n > 0) {
            done += static_cast<size_t>(n);
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            return false;
        }
    }
    return true;
}

static int make_memfd_copy(const char *path) {
    int in = open(path, O_RDONLY | O_CLOEXEC);
    if (in < 0) {
        std::fprintf(stderr, "stage=open failed errno=%d (%s)\n", errno, std::strerror(errno));
        return -1;
    }
    int fd = static_cast<int>(syscall(__NR_memfd_create, "zygisk-module", MFD_CLOEXEC));
    if (fd < 0) {
        std::fprintf(stderr, "stage=memfd_create failed errno=%d (%s)\n", errno, std::strerror(errno));
        close(in);
        return -1;
    }
    char buffer[16384];
    bool ok = true;
    while (true) {
        ssize_t count = read(in, buffer, sizeof(buffer));
        if (count == 0) break;
        if (count < 0 && errno == EINTR) continue;
        if (count < 0 || !write_all(fd, buffer, static_cast<size_t>(count))) {
            std::fprintf(stderr, "stage=copy failed errno=%d (%s)\n", errno, std::strerror(errno));
            ok = false;
            break;
        }
    }
    close(in);
    if (!ok || lseek(fd, 0, SEEK_SET) < 0) {
        if (ok) std::fprintf(stderr, "stage=seek failed errno=%d (%s)\n", errno, std::strerror(errno));
        close(fd);
        return -1;
    }
    return fd;
}

// Load several independent memfds in one process using NeoZygisk's shared
// virtual path, while keeping all previous handles open. No module entry call.
static int test_chain(int argc, char **argv) {
    constexpr int kMaxModules = 16;
    const int count = argc - 2;
    if (count < 2 || count > kMaxModules) {
        std::fprintf(stderr,
                     "usage: dcfg-dltest --chain <first.so> <second.so> [third.so ...]\n");
        return 2;
    }

    void *handles[kMaxModules]{};
    void *entries[kMaxModules]{};
    int fds[kMaxModules];
    for (int i = 0; i < kMaxModules; ++i) fds[i] = -1;
    bool ok = true;

    std::printf("chain loader: %d libraries, same alias=/jit-cache-zygisk\n", count);
    for (int i = 0; i < count; ++i) {
        const char *path = argv[i + 2];
        std::printf("module[%d] path=%s\n", i, path);
        std::fflush(stdout);
        fds[i] = make_memfd_copy(path);
        if (fds[i] < 0) {
            ok = false;
            break;
        }

        android_dlextinfo ext{};
        ext.flags = ANDROID_DLEXT_USE_LIBRARY_FD;
        ext.library_fd = fds[i];
        dlerror();
        handles[i] = android_dlopen_ext("/jit-cache-zygisk", RTLD_NOW, &ext);
        if (!handles[i]) {
            const char *error = dlerror();
            std::fprintf(stderr,
                         "module[%d] stage=android_dlopen_ext FAILED: %s\n",
                         i, error ? error : "<unavailable>");
            ok = false;
            break;
        }

        dlerror();
        entries[i] = dlsym(handles[i], "zygisk_module_entry");
        const char *error = dlerror();
        if (!entries[i] || error) {
            std::fprintf(stderr, "module[%d] stage=dlsym FAILED: %s\n",
                         i, error ? error : "<symbol missing>");
            ok = false;
            break;
        }

        std::printf("module[%d] dlopen=OK handle=%p entry=%p\n",
                    i, handles[i], entries[i]);
        for (int j = 0; j < i; ++j) {
            if (handles[i] == handles[j] || entries[i] == entries[j]) {
                std::fprintf(stderr,
                             "module[%d] COLLISION with module[%d]: same handle/entry\n",
                             i, j);
                ok = false;
                break;
            }
        }
        if (!ok) break;
    }

    std::printf("chain_result=%s (does NOT prove application process injection)\n",
                ok ? "PASS" : "FAIL");
    for (int i = count - 1; i >= 0; --i) {
        if (handles[i]) dlclose(handles[i]);
        if (fds[i] >= 0) close(fds[i]);
    }
    return ok ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc >= 2 && std::strcmp(argv[1], "--chain") == 0) {
        return test_chain(argc, argv);
    }
    const char *path = "/data/adb/modules/dcfg/zygisk/arm64-v8a.so";
    if (argc > 2) {
        std::fprintf(stderr, "usage: dcfg-dltest [path-to-arm64-v8a.so]\n");
        return 2;
    }
    if (argc == 2) path = argv[1];

    std::printf("DCFG ELF self-test (no module callbacks invoked)\n");
    std::printf("path=%s\n", path);
    std::fflush(stdout);

    int fd = make_memfd_copy(path);
    if (fd < 0) return 1;
    android_dlextinfo ext{};
    ext.flags = ANDROID_DLEXT_USE_LIBRARY_FD;
    ext.library_fd = fd;

    dlerror();
    void *handle = android_dlopen_ext("/jit-cache-zygisk", RTLD_NOW, &ext);
    if (!handle) {
        const char *error = dlerror();
        std::fprintf(stderr, "stage=android_dlopen_ext result=FAILED error=%s\n",
                     error ? error : "<unavailable>");
        close(fd);
        return 1;
    }
    std::printf("stage=android_dlopen_ext result=OK\n");

    dlerror();
    void *entry = dlsym(handle, "zygisk_module_entry");
    const char *entry_error = dlerror();
    if (!entry || entry_error) {
        std::fprintf(stderr, "stage=dlsym symbol=zygisk_module_entry result=FAILED error=%s\n",
                     entry_error ? entry_error : "<symbol absent>");
        dlclose(handle);
        close(fd);
        return 1;
    }
    std::printf("stage=dlsym symbol=zygisk_module_entry result=OK\n");
    std::printf("result=PASS (does not prove NeoZygisk injected this module into an app)\n");
    dlclose(handle);
    close(fd);
    return 0;
}
