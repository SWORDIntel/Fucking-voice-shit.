#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <dlfcn.h>
#include <stdarg.h>
#if defined(__ANDROID__) && !defined(PROBE_LOCAL_ABI)
#include <NeuralNetworks.h>
#else
/* Offline host smoke-test ABI; Android builds use the actual NDK header. */
typedef struct ANeuralNetworksDevice ANeuralNetworksDevice;
typedef struct ANeuralNetworksModel ANeuralNetworksModel;
typedef struct ANeuralNetworksCompilation ANeuralNetworksCompilation;
typedef struct ANeuralNetworksExecution ANeuralNetworksExecution;
typedef struct { int32_t type; uint32_t dimensionCount; const uint32_t *dimensions; float scale; int32_t zeroPoint; } ANeuralNetworksOperandType;
enum { ANEURALNETWORKS_ADD=0, ANEURALNETWORKS_INT32=1, ANEURALNETWORKS_TENSOR_QUANT8_ASYMM=5, ANEURALNETWORKS_FUSED_NONE=0 };
#endif
typedef ANeuralNetworksDevice Device;
typedef ANeuralNetworksModel Model;
typedef ANeuralNetworksCompilation Compilation;
typedef ANeuralNetworksExecution Execution;
typedef ANeuralNetworksOperandType Operand;
#define API(X) \
 X(int, getDeviceCount, (uint32_t *)) \
 X(int, getDevice, (uint32_t, Device **)) \
 X(int, Device_getName, (const Device *, const char **)) \
 X(int, Device_getType, (const Device *, int32_t *)) \
 X(int, Device_getFeatureLevel, (const Device *, int64_t *)) \
 X(int, Model_create, (Model **)) \
 X(int, Model_addOperand, (Model *, const Operand *)) \
 X(int, Model_setOperandValue, (Model *, int32_t, const void *, size_t)) \
 X(int, Model_addOperation, (Model *, int32_t, uint32_t, const uint32_t *, uint32_t, const uint32_t *)) \
 X(int, Model_identifyInputsAndOutputs, (Model *, uint32_t, const uint32_t *, uint32_t, const uint32_t *)) \
 X(int, Model_finish, (Model *)) \
 X(int, Model_getSupportedOperationsForDevices, (const Model *, const Device *const *, uint32_t, bool *)) \
 X(void, Model_free, (Model *)) \
 X(int, Compilation_createForDevices, (Model *, const Device *const *, uint32_t, Compilation **)) \
 X(int, Compilation_finish, (Compilation *)) \
 X(void, Compilation_free, (Compilation *)) \
 X(int, Execution_create, (Compilation *, Execution **)) \
 X(int, Execution_setInput, (Execution *, int32_t, const Operand *, const void *, size_t)) \
 X(int, Execution_setOutput, (Execution *, int32_t, const Operand *, void *, size_t)) \
 X(int, Execution_compute, (Execution *)) \
 X(void, Execution_free, (Execution *))

#define DECL(ret, name, args) ret (*name) args;
typedef struct { API(DECL) } Api;
#undef DECL

typedef struct { char *text; size_t cap; size_t used; } Report;
static void line(Report *r, const char *fmt, ...) {
    if (r->used >= r->cap) return;
    va_list v;
    va_start(v, fmt);
    int n = vsnprintf(r->text + r->used, r->cap - r->used, fmt, v);
    va_end(v);
    if (n > 0) r->used += (size_t)n < r->cap-r->used ? (size_t)n : r->cap-r->used;
}

static int try_add(const Api *p, Report *report, const Device *d) {
    Model *m = NULL;
    Compilation *c = NULL;
    Execution *e = NULL;
    int rc = 0, passed = 0;
    const Device *only[] = {d};
    const uint32_t dims[] = {1,2,2,1}, inputs[] = {0,1}, op[] = {0,1,2}, outputs[] = {3};
    const Operand q = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,4,dims,0.5f,128};
    const Operand scalar = {ANEURALNETWORKS_INT32,0,NULL,0,0};
    const int32_t activation = ANEURALNETWORKS_FUSED_NONE;
    const uint8_t a[] = {130,132,134,136}, b[] = {132,134,136,138}, expected[] = {134,138,142,146};
    uint8_t actual[4] = {0};
    bool supported = false;
#define CHECK(fn, ...) do { rc=p->fn(__VA_ARGS__); if(rc) { line(report,"  " #fn " failed: NNAPI status %d\n",rc); goto done; } } while(0)
    CHECK(Model_create,&m);
    CHECK(Model_addOperand,m,&q);
    CHECK(Model_addOperand,m,&q);
    CHECK(Model_addOperand,m,&scalar);
    CHECK(Model_addOperand,m,&q);
    CHECK(Model_setOperandValue,m,2,&activation,sizeof activation);
    CHECK(Model_addOperation,m,ANEURALNETWORKS_ADD,3,op,1,outputs);
    CHECK(Model_identifyInputsAndOutputs,m,2,inputs,1,outputs);
    CHECK(Model_finish,m);
    CHECK(Model_getSupportedOperationsForDevices,m,only,1,&supported);
    if (!supported) { line(report,"  Quantized ADD: unsupported by this driver.\n"); goto done; }
    CHECK(Compilation_createForDevices,m,only,1,&c);
    CHECK(Compilation_finish,c);
    CHECK(Execution_create,c,&e);
    CHECK(Execution_setInput,e,0,NULL,a,sizeof a);
    CHECK(Execution_setInput,e,1,NULL,b,sizeof b);
    CHECK(Execution_setOutput,e,0,NULL,actual,sizeof actual);
    CHECK(Execution_compute,e);
    passed = memcmp(actual,expected,sizeof actual)==0;
    line(report,"  Exclusive-device quantized ADD: %s [%u, %u, %u, %u]\n",
         passed ? "PASS" : "WRONG RESULT",actual[0],actual[1],actual[2],actual[3]);
done:
    if (e) p->Execution_free(e);
    if (c) p->Compilation_free(c);
    if (m) p->Model_free(m);
    return passed;
#undef CHECK
}

static int probe(char *out, size_t capacity) {
    Report r = {out,capacity,0};
    Api api = {0};
    int status = 2;
    void *lib = dlopen("libneuralnetworks.so", RTLD_NOW|RTLD_LOCAL);
    if (!lib) { line(&r,"NNAPI unavailable in this process: %s\n",dlerror()); return status; }
#define LOAD(ret, name, args) do { \
    void *symbol = dlsym(lib,"ANeuralNetworks" #name); \
    _Static_assert(sizeof symbol == sizeof api.name,"unsupported function pointer ABI"); \
    if(!symbol) { line(&r,"Missing NNAPI entry point: ANeuralNetworks" #name "\n"); goto done; } \
    memcpy(&api.name,&symbol,sizeof symbol); \
} while(0);
    API(LOAD)
#undef LOAD
    uint32_t count = 0;
    const int rc = api.getDeviceCount(&count);
    if (rc) { line(&r,"Device enumeration failed: NNAPI status %d\n",rc); goto done; }
    line(&r,"NNAPI devices visible to this process: %u\n",count);
    unsigned pass_accel = 0;
    for (uint32_t i=0; i<count; i++) {
        Device *d = NULL;
        const char *name = NULL;
        int32_t type = -1;
        int64_t feature = -1;
        int device_rc = api.getDevice(i,&d);
        if (device_rc || !d) { line(&r,"[%u] Device lookup failed (status %d)\n",i,device_rc); continue; }
        api.Device_getName(d,&name);
        api.Device_getType(d,&type);
        api.Device_getFeatureLevel(d,&feature);
        const char *kind = type==2 ? "CPU" : type==3 ? "GPU" : type==4 ? "accelerator" : "other/unknown";
        line(&r,"[%u] %s: %s (%d), feature level %lld\n",i,name?name:"unknown",kind,type,(long long)feature);
        if (try_add(&api,&r,d) && type==4) pass_accel++;
    }
    line(&r,"\nAccelerator-class devices passing exclusive ADD: %u\n",pass_accel);
    line(&r,"A PASS tests one operation through the named driver, not Whisper support or physical TPU utilization.\n");
    status = 0;
done:
    dlclose(lib);
    return status;
}

#ifdef PROBE_JNI
#include <jni.h>
JNIEXPORT jstring JNICALL Java_org_swordintel_pixelprobe_MainActivity_runProbe(JNIEnv *env, jclass cls) {
    (void)cls;
    char report[8192]={0};
    probe(report,sizeof report);
    return (*env)->NewStringUTF(env,report);
}
#else
int main(void) {
    char report[8192]={0};
    int status=probe(report,sizeof report);
    fputs(report,stdout);
    return status;
}
#endif
