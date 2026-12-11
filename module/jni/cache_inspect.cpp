// Independent DCFG Debug-only cache matcher; it uses the SAME runtime parser.
#include "config_cache.h"
#include "module_dir.h"

#include <fcntl.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>

int main(int argc, char **argv) {
    if (argc < 2 || argc > 4) {
        std::fprintf(stderr, "usage: dcfg-cache-inspect <package> [--child] [module-dir]\n");
        return 2;
    }
    const char *package = argv[1];
    bool child = false;
    const char *dir = "/data/adb/modules/dcfg";
    for (int i = 2; i < argc; ++i) {
        if (std::strcmp(argv[i], "--child") == 0) child = true;
        else dir = argv[i];
    }
    int fd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) {
        std::perror("module directory open");
        return 1;
    }
    dcfg_set_module_dir_fd(fd);
    MatchResult result;
    bool ok = dcfg_load_and_match_config_cache(package, child, result);
    dcfg_set_module_dir_fd(-1);

    if (!ok) {
        std::fprintf(stderr, "cache_read=FAILED directory=%s (missing/invalid cache)\n", dir);
        return 1;
    }
    std::printf("cache_read=OK package=%s child=%d hook_children=%d matched=%d\n",
                package, child ? 1 : 0, result.hook_children ? 1 : 0,
                result.matched ? 1 : 0);
    if (!result.matched) return 3;
    std::printf("profile=%s build_fields=%zu version_fields=%zu prop_fields=%zu resetprop=%d prop_hook=%d\n",
                result.profile_name.c_str(),
                result.profile.build.size(), result.profile.version_info.size(),
                result.profile.props.size(), result.profile.resetprop_enabled ? 1 : 0,
                static_cast<int>(result.profile.props_hook_mode));
    return 0;
}
