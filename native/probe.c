#define _POSIX_C_SOURCE 200809L
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <dlfcn.h>
#include <stdarg.h>
#include <time.h>
#if defined(__ANDROID__) && !defined(PROBE_LOCAL_ABI)
#include <android/NeuralNetworks.h>
#else
/* Offline host smoke-test ABI; Android builds use the actual NDK header. */
typedef struct ANeuralNetworksDevice ANeuralNetworksDevice;
typedef struct ANeuralNetworksModel ANeuralNetworksModel;
typedef struct ANeuralNetworksCompilation ANeuralNetworksCompilation;
typedef struct ANeuralNetworksExecution ANeuralNetworksExecution;
typedef struct { int32_t type; uint32_t dimensionCount; const uint32_t *dimensions; float scale; int32_t zeroPoint; } ANeuralNetworksOperandType;
enum { ANEURALNETWORKS_ADD=0, ANEURALNETWORKS_INT32=1, ANEURALNETWORKS_TENSOR_QUANT8_ASYMM=5, ANEURALNETWORKS_FUSED_NONE=0, ANEURALNETWORKS_TENSOR_FLOAT32=3, ANEURALNETWORKS_FULLY_CONNECTED=9 };
#endif
typedef ANeuralNetworksDevice Device;
typedef ANeuralNetworksModel Model;
typedef ANeuralNetworksCompilation Compilation;
typedef ANeuralNetworksExecution Execution;
typedef ANeuralNetworksOperandType Operand;
#define API(X) \
 X(int, _getDeviceCount, (uint32_t *)) \
 X(int, _getDevice, (uint32_t, Device **)) \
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
typedef struct {
    API(DECL)
    int (*measure_timing)(Execution *, bool);
    int (*get_duration)(const Execution *, int32_t, uint64_t *);
    int (*get_version)(const Device *, const char **);
} Api;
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

static uint64_t wall_ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) return 0;
    return (uint64_t)t.tv_sec*UINT64_C(1000000000)+(uint64_t)t.tv_nsec;
}

enum ProbeKind { QUANT_ADD, FLOAT_ADD, FLOAT_FC };
static int try_graph(const Api *p, Report *report, const Device *d, enum ProbeKind kind) {
    const char *label = kind==QUANT_ADD ? "QUANT8 ADD" : kind==FLOAT_ADD ? "FP32 ADD" : "FP32 FULLY_CONNECTED";
    Model *m = NULL;
    Compilation *c = NULL;
    Execution *e = NULL;
    int rc = 0, passed = 0;
    const Device *only[] = {d};
    const uint32_t dims[] = {1,2,2,1}, add_inputs[] = {0,1}, add_op[] = {0,1,2}, add_outputs[] = {3};
    const uint32_t fc_inputs[] = {0}, fc_op[] = {0,1,2,3}, fc_outputs[] = {4};
    const uint32_t vector[] = {1,4}, weights_dim[] = {2,4}, bias_dim[] = {2}, result_dim[] = {1,2};
    const Operand q = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,4,dims,0.5f,128};
    const Operand f = {ANEURALNETWORKS_TENSOR_FLOAT32,4,dims,0,0};
    const Operand scalar = {ANEURALNETWORKS_INT32,0,NULL,0,0};
    const Operand x = {ANEURALNETWORKS_TENSOR_FLOAT32,2,vector,0,0};
    const Operand w = {ANEURALNETWORKS_TENSOR_FLOAT32,2,weights_dim,0,0};
    const Operand bias_type = {ANEURALNETWORKS_TENSOR_FLOAT32,1,bias_dim,0,0};
    const Operand y = {ANEURALNETWORKS_TENSOR_FLOAT32,2,result_dim,0,0};
    const int32_t activation = ANEURALNETWORKS_FUSED_NONE;
    const uint8_t a[] = {130,132,134,136}, b[] = {132,134,136,138}, expected[] = {134,138,142,146};
    const float fa[] = {1,2,3,4}, fb[] = {2,3,4,5}, f_expected[] = {3,5,7,9};
    const float weights[] = {1,2,3,4, 4,3,2,1}, bias[] = {1,-1}, fc_expected[] = {31,19};
    uint8_t actual[4] = {0};
    float f_actual[4] = {0};
    bool supported = false;
#define CHECK(fn, ...) do { rc=p->fn(__VA_ARGS__); if(rc) { line(report,"  %s: " #fn " failed (NNAPI %d)\n",label,rc); goto done; } } while(0)
    CHECK(Model_create,&m);
    if (kind==FLOAT_FC) {
        CHECK(Model_addOperand,m,&x);
        CHECK(Model_addOperand,m,&w);
        CHECK(Model_addOperand,m,&bias_type);
        CHECK(Model_addOperand,m,&scalar);
        CHECK(Model_addOperand,m,&y);
        CHECK(Model_setOperandValue,m,1,weights,sizeof weights);
        CHECK(Model_setOperandValue,m,2,bias,sizeof bias);
        CHECK(Model_setOperandValue,m,3,&activation,sizeof activation);
        CHECK(Model_addOperation,m,ANEURALNETWORKS_FULLY_CONNECTED,4,fc_op,1,fc_outputs);
        CHECK(Model_identifyInputsAndOutputs,m,1,fc_inputs,1,fc_outputs);
    } else {
        const Operand *t = kind==QUANT_ADD ? &q : &f;
        CHECK(Model_addOperand,m,t);
        CHECK(Model_addOperand,m,t);
        CHECK(Model_addOperand,m,&scalar);
        CHECK(Model_addOperand,m,t);
        CHECK(Model_setOperandValue,m,2,&activation,sizeof activation);
        CHECK(Model_addOperation,m,ANEURALNETWORKS_ADD,3,add_op,1,add_outputs);
        CHECK(Model_identifyInputsAndOutputs,m,2,add_inputs,1,add_outputs);
    }
    CHECK(Model_finish,m);
    CHECK(Model_getSupportedOperationsForDevices,m,only,1,&supported);
    if (!supported) { line(report,"  %s: unsupported by this driver.\n",label); goto done; }
    const uint64_t compile_start=wall_ns();
    CHECK(Compilation_createForDevices,m,only,1,&c);
    CHECK(Compilation_finish,c);
    const uint64_t compile_end=wall_ns();
    CHECK(Execution_create,c,&e);
    if (kind==QUANT_ADD) {
        CHECK(Execution_setInput,e,0,NULL,a,sizeof a);
        CHECK(Execution_setInput,e,1,NULL,b,sizeof b);
        CHECK(Execution_setOutput,e,0,NULL,actual,sizeof actual);
    } else {
        CHECK(Execution_setInput,e,0,NULL,fa,sizeof fa);
        if (kind==FLOAT_ADD) { CHECK(Execution_setInput,e,1,NULL,fb,sizeof fb); }
        CHECK(Execution_setOutput,e,0,NULL,f_actual,kind==FLOAT_ADD ? sizeof f_actual : sizeof fc_expected);
    }
    const bool timing_enabled=p->measure_timing && p->get_duration && p->measure_timing(e,true)==0;
    const uint64_t execution_start=wall_ns();
    CHECK(Execution_compute,e);
    const uint64_t execution_end=wall_ns();
    if (kind==QUANT_ADD) {
        passed = memcmp(actual,expected,sizeof actual)==0;
        line(report,"  %s: %s [%u, %u, %u, %u]\n",label,passed?"PASS":"WRONG RESULT",actual[0],actual[1],actual[2],actual[3]);
    } else {
        const float *expect = kind==FLOAT_ADD ? f_expected : fc_expected;
        int n = kind==FLOAT_ADD ? 4 : 2;
        passed=1;
        line(report,"  %s output:",label);
        for (int i=0;i<n;i++) {
            float diff = f_actual[i]-expect[i];
            if (!(diff>=-0.01f && diff<=0.01f)) passed=0;
            line(report," %g",(double)f_actual[i]);
        }
        line(report," (%s)\n",passed?"PASS":"WRONG RESULT");
    }
    if (compile_start && execution_start && compile_end>=compile_start && execution_end>=execution_start) {
        line(report,"    Setup/compile %.3f ms; one synchronous execution %.3f ms (wall).\n",
             (double)(compile_end-compile_start)/1e6,(double)(execution_end-execution_start)/1e6);
    }
    uint64_t hardware=UINT64_MAX, driver=UINT64_MAX;
    if (timing_enabled) {
        /* Android NDK DurationCode: 0=ON_HARDWARE, 1=IN_DRIVER. */
        if (p->get_duration(e,0,&hardware)!=0) hardware=UINT64_MAX;
        if (p->get_duration(e,1,&driver)!=0) driver=UINT64_MAX;
    }
    if (hardware!=UINT64_MAX && hardware>0) line(report,"    Driver-reported ON_HARDWARE: %llu ns.\n",(unsigned long long)hardware);
    else line(report,"    Driver-reported ON_HARDWARE: unavailable.\n");
    if (driver!=UINT64_MAX && driver>0) line(report,"    Driver-reported IN_DRIVER: %llu ns.\n",(unsigned long long)driver);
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
#define OPTIONAL(member, symbol_name) do { \
    void *symbol = dlsym(lib,symbol_name); \
    _Static_assert(sizeof symbol == sizeof api.member,"unsupported function pointer ABI"); \
    if (symbol) memcpy(&api.member,&symbol,sizeof symbol); \
} while(0)
    OPTIONAL(measure_timing,"ANeuralNetworksExecution_setMeasureTiming");
    OPTIONAL(get_duration,"ANeuralNetworksExecution_getDuration");
    OPTIONAL(get_version,"ANeuralNetworksDevice_getVersion");
#undef OPTIONAL
    uint32_t count = 0;
    const int rc = api._getDeviceCount(&count);
    if (rc) { line(&r,"Device enumeration failed: NNAPI status %d\n",rc); goto done; }
    line(&r,"NNAPI devices visible to this process: %u\n",count);
    unsigned pass_accel = 0;
    for (uint32_t i=0; i<count; i++) {
        Device *d = NULL;
        const char *name = NULL;
        int32_t type = -1;
        int64_t feature = -1;
        int device_rc = api._getDevice(i,&d);
        if (device_rc || !d) { line(&r,"[%u] Device lookup failed (status %d)\n",i,device_rc); continue; }
        api.Device_getName(d,&name);
        api.Device_getType(d,&type);
        api.Device_getFeatureLevel(d,&feature);
        const char *kind = type==2 ? "CPU" : type==3 ? "GPU" : type==4 ? "accelerator" : "other/unknown";
        line(&r,"[%u] %s: %s (%d), feature level %lld\n",i,name?name:"unknown",kind,type,(long long)feature);
        const char *version=NULL;
        if (api.get_version && !api.get_version(d,&version) && version) line(&r,"  Driver version: %s\n",version);
        int any=0;
        for (int k=QUANT_ADD;k<=FLOAT_FC;k++) any |= try_graph(&api,&r,d,(enum ProbeKind)k);
        if (any && type==4) pass_accel++;
    }
    line(&r,"\nAccelerator-class devices passing at least one exclusive test: %u\n",pass_accel);
    line(&r,"A PASS tests only that graph through the named driver, not Whisper support or physical TPU utilization.\n");
    status = 0;
done:
    dlclose(lib);
    return status;
}

#ifdef PROBE_JNI
#include <jni.h>
#include "vulkan_probe.inc"
JNIEXPORT jstring JNICALL Java_org_swordintel_pixelprobe_MainActivity_runProbe(JNIEnv *env, jclass cls) {
    (void)cls;
    char report[8192]={0};
    probe(report,sizeof report);
    Report r={report,sizeof report,strlen(report)};
    vulkan_report(&r);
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
