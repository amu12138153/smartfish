#include <onnxruntime_c_api.h>

#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {
struct Runtime {
    explicit Runtime(const OrtApi* api) : api(api) {}
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;

    ~Runtime() {
        if (session) api->ReleaseSession(session);
        if (options) api->ReleaseSessionOptions(options);
        if (env) api->ReleaseEnv(env);
    }

    void check(OrtStatus* status) const {
        if (!status) return;
        std::runtime_error err(api->GetErrorMessage(status));
        api->ReleaseStatus(status);
        throw err;
    }

    void checkNames(bool inputs, const char* const* expected, size_t count) const {
        size_t actual = 0;
        check(inputs ? api->SessionGetInputCount(session, &actual)
                     : api->SessionGetOutputCount(session, &actual));
        const char* kind = inputs ? "Input" : "Output";
        std::cout << kind << " count: " << actual << '\n';
        if (actual != count)
            throw std::runtime_error("Unexpected number of model tensors");

        OrtAllocator* allocator = nullptr;
        check(api->GetAllocatorWithDefaultOptions(&allocator));
        for (size_t i = 0; i < count; ++i) {
            char* name = nullptr;
            check(inputs ? api->SessionGetInputName(session, i, allocator, &name)
                         : api->SessionGetOutputName(session, i, allocator, &name));
            if (!name) throw std::runtime_error("Missing tensor name");
            bool matches = std::strcmp(name, expected[i]) == 0;
            std::cout << kind << "[" << i << "]: " << name << '\n';
            allocator->Free(allocator, name);
            if (!matches) throw std::runtime_error("Unexpected tensor name");
        }
    }

    const OrtApi* api;
    OrtEnv* env = nullptr;
    OrtSessionOptions* options = nullptr;
    OrtSession* session = nullptr;
};
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "Usage: ./ort_check models/water_v4_do_Q.onnx\n";
        return 1;
    }
    const OrtApiBase* base = OrtGetApiBase();
    const OrtApi* api = base->GetApi(ORT_API_VERSION);
    if (!api) {
        std::cerr << "ONNX Runtime API version mismatch\n";
        return 1;
    }
    std::cout << "ONNX Runtime: " << base->GetVersionString() << std::endl;
    try {
        Runtime rt(api);
        rt.check(api->CreateEnv(ORT_LOGGING_LEVEL_WARNING, "FishMonitor", &rt.env));
        rt.check(api->CreateSessionOptions(&rt.options));
        rt.check(api->SetIntraOpNumThreads(rt.options, 2));
        rt.check(api->CreateSession(rt.env, argv[1], rt.options, &rt.session));
        const char* inputs[] = {"images", "orig_target_sizes", "water"};
        const char* outputs[] = {"labels", "boxes", "scores"};
        rt.checkNames(true, inputs, 3);
        rt.checkNames(false, outputs, 3);
        std::cout << "Model loaded successfully" << std::endl;
    } catch (const std::exception& error) {
        std::cerr << "Model check failed: " << error.what() << std::endl;
        return 1;
    }
    return 0;
}
