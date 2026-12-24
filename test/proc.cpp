// proc <plugin.so> <in.f32> <out.f32> <normalised parameter values>
#include "mpc_vst2_abi.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <vector>
static intptr_t host(AEffect*, int32_t op, int32_t, intptr_t, void*, float) { return op == 1 ? 2400 : 0; }
int main(int, char** av) {
    void* h = dlopen(av[1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
    auto entry = (AEffect* (*)(audioMasterCallback))dlsym(h, "VSTPluginMain");
    FILE* f = fopen(av[2], "rb"); std::vector<float> in; float v;
    while (fread(&v, 4, 1, f) == 1) in.push_back(v);
    fclose(f);
    AEffect* e = entry(host);
    e->dispatcher(e, effOpen, 0, 0, nullptr, 0); e->dispatcher(e, effSetSampleRate, 0, 0, nullptr, 44100);
    e->dispatcher(e, effSetBlockSize, 0, 128, nullptr, 0);
    for (int i = 0; av[4 + i]; ++i) e->setParameter(e, i, atof(av[4 + i]));
    e->dispatcher(e, effMainsChanged, 0, 1, nullptr, 0);
    std::vector<float> out(in.size()), r(in.size());
    auto t0 = std::chrono::steady_clock::now();
    for (size_t p = 0; p < in.size(); p += 128) {
        int k = in.size() - p < 128 ? in.size() - p : 128; float* i2[2] = {&in[p], &in[p]}; float* o2[2] = {&out[p], &r[p]};
        e->processReplacing(e, i2, o2, k);
    }
    double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    printf("cpu %.2f %% (mono)\n", 100 * s / (in.size() / 44100.0));
    f = fopen(av[3], "wb"); fwrite(out.data(), 4, out.size(), f); fclose(f);
}
