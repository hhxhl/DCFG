#include <sys/types.h>
#include <cstdint>
#include <android/log.h>
#include <unistd.h>
#include "zygisk.hpp"

namespace {
void report(const char* stage) {
    __android_log_print(ANDROID_LOG_INFO, "ZygiskLifecycleTest",
                        "%s pid=%d", stage, static_cast<int>(getpid()));
}

class LifecycleTest final : public zygisk::ModuleBase {
public:
    void onLoad(zygisk::Api*, JNIEnv*) override {
        report("onLoad");
    }

    void preAppSpecialize(zygisk::AppSpecializeArgs*) override {
        report("preAppSpecialize");
    }

    void postAppSpecialize(const zygisk::AppSpecializeArgs*) override {
        report("postAppSpecialize");
    }
};
}

REGISTER_ZYGISK_MODULE(LifecycleTest)
