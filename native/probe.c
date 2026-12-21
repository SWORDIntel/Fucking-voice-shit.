#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <dlfcn.h>
#include <stdarg.h>
#include <time.h>
#if defined(__ANDROID__) && !defined(PROBE_LOCAL_ABI)
#ifdef __has_include
#if __has_include(<android/NeuralNetworks.h>)
#include <android/NeuralNetworks.h>
#else
#include <NeuralNetworks.h>
#endif
#else
#include <android/NeuralNetworks.h>
#endif
#else
/* Offline host smoke-test ABI; Android builds use the actual NDK header. */
typedef struct ANeuralNetworksDevice ANeuralNetworksDevice;
typedef struct ANeuralNetworksModel ANeuralNetworksModel;
typedef struct ANeuralNetworksCompilation ANeuralNetworksCompilation;
typedef struct ANeuralNetworksExecution ANeuralNetworksExecution;
typedef struct ANeuralNetworksBurst ANeuralNetworksBurst;
typedef struct ANeuralNetworksMemory ANeuralNetworksMemory;
typedef struct { uint32_t channelDim; uint32_t scaleCount; const float *scales; } ANeuralNetworksSymmPerChannelQuantParams;
typedef struct { int32_t type; uint32_t dimensionCount; const uint32_t *dimensions; float scale; int32_t zeroPoint; } ANeuralNetworksOperandType;
enum { ANEURALNETWORKS_ADD=0, ANEURALNETWORKS_INT32=1, ANEURALNETWORKS_TENSOR_QUANT8_ASYMM=5, ANEURALNETWORKS_FUSED_NONE=0, ANEURALNETWORKS_TENSOR_FLOAT32=3, ANEURALNETWORKS_FULLY_CONNECTED=9 };
#endif
typedef ANeuralNetworksDevice Device;
typedef ANeuralNetworksModel Model;
typedef ANeuralNetworksCompilation Compilation;
typedef ANeuralNetworksExecution Execution;
typedef ANeuralNetworksBurst Burst;
typedef ANeuralNetworksMemory Memory;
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
    int (*burst_create)(Compilation *, Burst **);
    void (*burst_free)(Burst *);
    int (*exec_burst_compute)(Execution *, Burst *);
    int (*exec_set_reusable)(Execution *, bool);
    int (*comp_set_caching)(Compilation *, const char *, const uint8_t *);
    int (*comp_set_preference)(Compilation *, int32_t);
    int (*mem_create_from_fd)(size_t, int, int, size_t, Memory **);
    void (*mem_free)(Memory *);
    int (*exec_set_input_mem)(Execution *, int32_t, const Operand *, const Memory *, size_t, size_t);
    int (*exec_set_output_mem)(Execution *, int32_t, const Operand *, const Memory *, size_t, size_t);
    int (*model_set_op_val_mem)(Model *, int32_t, const Memory *, size_t, size_t);
    int (*model_set_symm_per_ch)(Model *, int32_t, const ANeuralNetworksSymmPerChannelQuantParams *);
} Api;
#undef DECL

#ifdef __ANDROID__
#include <android/log.h>
#endif

typedef struct { char *text; size_t cap; size_t used; } Report;
static void line(Report *r, const char *fmt, ...) {
    char tmp[1024];
    va_list v;
    va_start(v, fmt);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, v);
    va_end(v);
    if (n <= 0) return;
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_INFO, "PixelProbe", "%s", tmp);
#endif
    if (r->used < r->cap) {
        size_t copy = (size_t)n < r->cap - r->used - 1 ? (size_t)n : r->cap - r->used - 1;
        memcpy(r->text + r->used, tmp, copy);
        r->used += copy;
        r->text[r->used] = '\0';
    }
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

#if defined(__ANDROID__) && defined(__aarch64__)
#include <arm_neon.h>
#include <pthread.h>
#include <sched.h>
#include <stdlib.h>

static void bench_check_op(const Api *p, Report *r, const Device *d, const char *name,
                           int32_t op, uint32_t n_operands, const Operand *ops,
                           const void *const *vals, const size_t *val_sizes,
                           uint32_t n_in, const uint32_t *ins,
                           uint32_t n_op_in, const uint32_t *op_ins,
                           uint32_t n_out, const uint32_t *outs) {
    const Device *only[] = {d};
    Model *m = NULL;
    Compilation *c = NULL;
    bool supported = false;
    int rc = p->Model_create(&m);
    if (rc) { line(r, "  OP %-16s: Model_create err %d\n", name, rc); goto out; }
    for (uint32_t i = 0; i < n_operands; i++) {
        if ((rc = p->Model_addOperand(m, &ops[i]))) {
            line(r, "  OP %-16s: addOperand[%u] err %d\n", name, i, rc);
            goto out;
        }
        if (vals && vals[i] && val_sizes && val_sizes[i]) {
            if ((rc = p->Model_setOperandValue(m, (int32_t)i, vals[i], val_sizes[i]))) {
                line(r, "  OP %-16s: setOperandValue[%u] err %d\n", name, i, rc);
                goto out;
            }
        }
    }
    if ((rc = p->Model_addOperation(m, op, n_op_in, op_ins, n_out, outs))) {
        line(r, "  OP %-16s: addOp err %d\n", name, rc);
        goto out;
    }
    if ((rc = p->Model_identifyInputsAndOutputs(m, n_in, ins, n_out, outs))) {
        line(r, "  OP %-16s: idIO err %d\n", name, rc);
        goto out;
    }
    if ((rc = p->Model_finish(m))) {
        line(r, "  OP %-16s: Model_finish err %d\n", name, rc);
        goto out;
    }
    if ((rc = p->Model_getSupportedOperationsForDevices(m, only, 1, &supported))) {
        line(r, "  OP %-16s: getSupported err %d\n", name, rc);
        goto out;
    }
    if (!supported) {
        line(r, "  OP %-16s: REJECTED (unsupported)\n", name);
        goto out;
    }
    rc = p->Compilation_createForDevices(m, only, 1, &c);
    if (!rc) rc = p->Compilation_finish(c);
    if (rc) line(r, "  OP %-16s: REJECTED (compile err %d)\n", name, rc);
    else line(r, "  OP %-16s: SUPPORTED (compiled)\n", name);
out:
    if (c) p->Compilation_free(c);
    if (m) p->Model_free(m);
}

static void probe_tpu_op_matrix(const Api *p, Report *r, const Device *d) {
    line(r, "\n  --- Darwinn QUANT8_ASYMM ASR Op Matrix ---\n");
    const int32_t act_none = ANEURALNETWORKS_FUSED_NONE;
    const int32_t pad_same = ANEURALNETWORKS_PADDING_SAME;
    const int32_t stride1 = 1;
    const float beta = 1.0f;
    const Operand scalar_i32 = {ANEURALNETWORKS_INT32, 0, NULL, 0, 0};
    const Operand scalar_f32 = {ANEURALNETWORKS_FLOAT32, 0, NULL, 0, 0};

    /* FULLY_CONNECTED [16,64] x [64,64] + [64] -> [16,64] */
    {
        const uint32_t d_x[]={16,64}, d_w[]={64,64}, d_b[]={64}, d_y[]={16,64};
        const Operand ops[] = {
            {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_x,0.02f,128},
            {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_w,0.02f,128},
            {ANEURALNETWORKS_TENSOR_INT32,1,d_b,0.0004f,0},
            scalar_i32,
            {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_y,0.1f,128},
        };
        uint8_t *w = calloc(64*64, 1); int32_t *b = calloc(64, sizeof(int32_t));
        const void *vals[] = {NULL, w, b, &act_none, NULL};
        const size_t vsz[] = {0, 64*64, 64*sizeof(int32_t), sizeof(act_none), 0};
        const uint32_t ins[]={0}, op_ins[]={0,1,2,3}, outs[]={4};
        if (w && b) bench_check_op(p,r,d,"FULLY_CONNECTED",ANEURALNETWORKS_FULLY_CONNECTED,5,ops,vals,vsz,1,ins,4,op_ins,1,outs);
        free(w); free(b);
    }
    /* CONV_2D [1,1,160,80] x [32,1,3,80] -> [1,1,160,32] */
    {
        const uint32_t d_x[]={1,1,160,80}, d_w[]={32,1,3,80}, d_b[]={32}, d_y[]={1,1,160,32};
        const Operand ops[] = {
            {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,4,d_x,0.02f,128},
            {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,4,d_w,0.02f,128},
            {ANEURALNETWORKS_TENSOR_INT32,1,d_b,0.0004f,0},
            scalar_i32, scalar_i32, scalar_i32, scalar_i32,
            {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,4,d_y,0.1f,128},
        };
        uint8_t *w = calloc(32*1*3*80, 1); int32_t *b = calloc(32, sizeof(int32_t));
        const void *vals[] = {NULL, w, b, &pad_same, &stride1, &stride1, &act_none, NULL};
        const size_t vsz[] = {0, 32*1*3*80, 32*sizeof(int32_t), sizeof(int32_t), sizeof(int32_t), sizeof(int32_t), sizeof(int32_t), 0};
        const uint32_t ins[]={0}, op_ins[]={0,1,2,3,4,5,6}, outs[]={7};
        if (w && b) bench_check_op(p,r,d,"CONV_2D",ANEURALNETWORKS_CONV_2D,8,ops,vals,vsz,1,ins,7,op_ins,1,outs);
        free(w); free(b);
    }
    /* MUL [1,4,4,16] */
    {
        const uint32_t d_t[]={1,4,4,16};
        const Operand q = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,4,d_t,0.02f,128};
        const Operand ops[] = {q, q, scalar_i32, q};
        const void *vals[] = {NULL, NULL, &act_none, NULL};
        const size_t vsz[] = {0, 0, sizeof(act_none), 0};
        const uint32_t ins[]={0,1}, op_ins[]={0,1,2}, outs[]={3};
        bench_check_op(p,r,d,"MUL",ANEURALNETWORKS_MUL,4,ops,vals,vsz,2,ins,3,op_ins,1,outs);
    }
    /* SOFTMAX [16,64] */
    {
        const uint32_t d_t[]={16,64};
        const Operand q_in = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_t,0.05f,128};
        const Operand q_out = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_t,1.0f/256.0f,0};
        const Operand ops[] = {q_in, scalar_f32, q_out};
        const void *vals[] = {NULL, &beta, NULL};
        const size_t vsz[] = {0, sizeof(beta), 0};
        const uint32_t ins[]={0}, op_ins[]={0,1}, outs[]={2};
        bench_check_op(p,r,d,"SOFTMAX",ANEURALNETWORKS_SOFTMAX,3,ops,vals,vsz,1,ins,2,op_ins,1,outs);
    }
    /* TANH [16,64] */
    {
        const uint32_t d_t[]={16,64};
        const Operand q_in = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_t,0.05f,128};
        const Operand q_out = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_t,1.0f/128.0f,128};
        const Operand ops[] = {q_in, q_out};
        const uint32_t ins[]={0}, op_ins[]={0}, outs[]={1};
        bench_check_op(p,r,d,"TANH",ANEURALNETWORKS_TANH,2,ops,NULL,NULL,1,ins,1,op_ins,1,outs);
    }
    /* LOGISTIC [16,64] */
    {
        const uint32_t d_t[]={16,64};
        const Operand q_in = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_t,0.05f,128};
        const Operand q_out = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_t,1.0f/256.0f,0};
        const Operand ops[] = {q_in, q_out};
        const uint32_t ins[]={0}, op_ins[]={0}, outs[]={1};
        bench_check_op(p,r,d,"LOGISTIC",ANEURALNETWORKS_LOGISTIC,2,ops,NULL,NULL,1,ins,1,op_ins,1,outs);
    }
    /* RESHAPE [1,16,64] -> [16,64] */
    {
        const uint32_t d_in[]={1,16,64}, d_sh[]={2}, d_out[]={16,64};
        const int32_t sh[]={16,64};
        const Operand ops[] = {
            {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,3,d_in,0.05f,128},
            {ANEURALNETWORKS_TENSOR_INT32,1,d_sh,0.0f,0},
            {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_out,0.05f,128},
        };
        const void *vals[] = {NULL, sh, NULL};
        const size_t vsz[] = {0, sizeof(sh), 0};
        const uint32_t ins[]={0}, op_ins[]={0,1}, outs[]={2};
        bench_check_op(p,r,d,"RESHAPE",ANEURALNETWORKS_RESHAPE,3,ops,vals,vsz,1,ins,2,op_ins,1,outs);
    }
    /* TRANSPOSE [1,16,64] perm [0,2,1] -> [1,64,16] */
    {
        const uint32_t d_in[]={1,16,64}, d_pm[]={3}, d_out[]={1,64,16};
        const int32_t pm[]={0,2,1};
        const Operand ops[] = {
            {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,3,d_in,0.05f,128},
            {ANEURALNETWORKS_TENSOR_INT32,1,d_pm,0.0f,0},
            {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,3,d_out,0.05f,128},
        };
        const void *vals[] = {NULL, pm, NULL};
        const size_t vsz[] = {0, sizeof(pm), 0};
        const uint32_t ins[]={0}, op_ins[]={0,1}, outs[]={2};
        bench_check_op(p,r,d,"TRANSPOSE",ANEURALNETWORKS_TRANSPOSE,3,ops,vals,vsz,1,ins,2,op_ins,1,outs);
    }
}

/* Whisper small.en FFN Matmul Gate: [300, 768] x [3072, 768]^T + [3072] -> [300, 3072] */
#define GATE_M 300
#define GATE_K 768
#define GATE_N 3072
#define GATE_WARMUP 3
#define GATE_ITERS 20
#define GATE_THREADS 4

typedef struct {
    const int8_t *a;
    const int8_t *w;
    const int32_t *bias;
    int32_t *out;
    int m_start;
    int m_end;
    int pin_cpu;
} NeonJob;

static void *neon_ffn_worker(void *arg) {
    NeonJob *j = (NeonJob *)arg;
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(j->pin_cpu, &set);
    sched_setaffinity(0, sizeof(set), &set);

    const int8_t *a = j->a;
    const int8_t *w = j->w;
    const int32_t *bias = j->bias;
    int32_t *out = j->out;

    for (int m = j->m_start; m < j->m_end; m++) {
        const int8_t *arow = a + (size_t)m * GATE_K;
        int32_t *orow = out + (size_t)m * GATE_N;
        for (int n = 0; n < GATE_N; n += 4) {
            const int8_t *w0 = w + (size_t)(n + 0) * GATE_K;
            const int8_t *w1 = w + (size_t)(n + 1) * GATE_K;
            const int8_t *w2 = w + (size_t)(n + 2) * GATE_K;
            const int8_t *w3 = w + (size_t)(n + 3) * GATE_K;
            int32x4_t acc0 = vdupq_n_s32(0);
            int32x4_t acc1 = vdupq_n_s32(0);
            int32x4_t acc2 = vdupq_n_s32(0);
            int32x4_t acc3 = vdupq_n_s32(0);
            for (int k = 0; k < GATE_K; k += 16) {
                int8x16_t va = vld1q_s8(arow + k);
                acc0 = vdotq_s32(acc0, va, vld1q_s8(w0 + k));
                acc1 = vdotq_s32(acc1, va, vld1q_s8(w1 + k));
                acc2 = vdotq_s32(acc2, va, vld1q_s8(w2 + k));
                acc3 = vdotq_s32(acc3, va, vld1q_s8(w3 + k));
            }
            orow[n + 0] = vaddvq_s32(acc0) + bias[n + 0];
            orow[n + 1] = vaddvq_s32(acc1) + bias[n + 1];
            orow[n + 2] = vaddvq_s32(acc2) + bias[n + 2];
            orow[n + 3] = vaddvq_s32(acc3) + bias[n + 3];
        }
    }
    return NULL;
}

static void probe_whisper_ffn_gate(const Api *p, Report *r, const Device *d) {
    line(r, "\n  --- Whisper small.en FFN Gate [300,768]x[3072,768] (1.4156 GOPS) ---\n");
    const size_t a_sz = (size_t)GATE_M * GATE_K;
    const size_t w_sz = (size_t)GATE_N * GATE_K;
    const size_t b_sz = (size_t)GATE_N;
    const size_t o_sz = (size_t)GATE_M * GATE_N;

    uint8_t *a_u8 = malloc(a_sz);
    uint8_t *w_u8 = malloc(w_sz);
    int32_t *bias = malloc(b_sz * sizeof(int32_t));
    uint8_t *o_u8 = malloc(o_sz);
    int8_t *a_s8 = malloc(a_sz);
    int8_t *w_s8 = malloc(w_sz);
    int32_t *o_s32 = malloc(o_sz * sizeof(int32_t));
    if (!a_u8 || !w_u8 || !bias || !o_u8 || !a_s8 || !w_s8 || !o_s32) {
        line(r, "  Gate OOM allocating buffers\n");
        goto free_bufs;
    }

    uint32_t rng = 0x12345678u;
    for (size_t i = 0; i < a_sz; i++) {
        rng = rng * 1664525u + 1013904223u;
        int8_t v = (int8_t)((rng >> 24) & 0x3f) - 32;
        a_s8[i] = v;
        a_u8[i] = (uint8_t)(128 + v);
    }
    for (size_t i = 0; i < w_sz; i++) {
        rng = rng * 1664525u + 1013904223u;
        int8_t v = (int8_t)((rng >> 24) & 0x3f) - 32;
        w_s8[i] = v;
        w_u8[i] = (uint8_t)(128 + v);
    }
    for (size_t i = 0; i < b_sz; i++) bias[i] = (int32_t)(i % 17) - 8;

    const double gops_per_run = (2.0 * (double)GATE_M * (double)GATE_K * (double)GATE_N) / 1e9;

    /* 1. Exclusive google-edgetpu benchmark */
    double tpu_mean_ms = 0.0, tpu_min_ms = 1e9;
    {
        const Device *only[] = {d};
        const uint32_t d_x[]={GATE_M,GATE_K}, d_w[]={GATE_N,GATE_K}, d_b[]={GATE_N}, d_y[]={GATE_M,GATE_N};
        const Operand op_x = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_x,0.02f,128};
        const Operand op_w = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_w,0.02f,128};
        const Operand op_b = {ANEURALNETWORKS_TENSOR_INT32,1,d_b,0.0004f,0};
        const Operand op_a = {ANEURALNETWORKS_INT32,0,NULL,0,0};
        const Operand op_y = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_y,0.1f,128};
        const int32_t act = ANEURALNETWORKS_FUSED_NONE;
        const uint32_t ins[]={0}, op_ins[]={0,1,2,3}, outs[]={4};
        Model *m = NULL; Compilation *c = NULL;
        bool supported = false;
        int rc = 0;
#define GCHECK(fn, ...) do { rc = p->fn(__VA_ARGS__); if (rc) { line(r, "  TPU Gate: " #fn " failed (NNAPI %d)\n", rc); goto tpu_done; } } while (0)
        GCHECK(Model_create, &m);
        GCHECK(Model_addOperand, m, &op_x);
        GCHECK(Model_addOperand, m, &op_w);
        GCHECK(Model_addOperand, m, &op_b);
        GCHECK(Model_addOperand, m, &op_a);
        GCHECK(Model_addOperand, m, &op_y);
        GCHECK(Model_setOperandValue, m, 1, w_u8, w_sz);
        GCHECK(Model_setOperandValue, m, 2, bias, b_sz * sizeof(int32_t));
        GCHECK(Model_setOperandValue, m, 3, &act, sizeof(act));
        GCHECK(Model_addOperation, m, ANEURALNETWORKS_FULLY_CONNECTED, 4, op_ins, 1, outs);
        GCHECK(Model_identifyInputsAndOutputs, m, 1, ins, 1, outs);
        GCHECK(Model_finish, m);
        GCHECK(Model_getSupportedOperationsForDevices, m, only, 1, &supported);
        if (!supported) { line(r, "  TPU Gate: unsupported by driver.\n"); goto tpu_done; }
        uint64_t cs = wall_ns();
        GCHECK(Compilation_createForDevices, m, only, 1, &c);
        GCHECK(Compilation_finish, c);
        uint64_t ce = wall_ns();
        double compile_ms = (double)(ce - cs) / 1e6;

        double hw_sum_ms = 0.0, drv_sum_ms = 0.0;
        int hw_cnt = 0, drv_cnt = 0;
        double wall_sum_ms = 0.0;
        for (int it = 0; it < GATE_WARMUP + GATE_ITERS; it++) {
            Execution *e = NULL;
            GCHECK(Execution_create, c, &e);
            GCHECK(Execution_setInput, e, 0, NULL, a_u8, a_sz);
            GCHECK(Execution_setOutput, e, 0, NULL, o_u8, o_sz);
            bool timing_ok = p->measure_timing && p->get_duration && p->measure_timing(e, true) == 0;
            uint64_t t0 = wall_ns();
            rc = p->Execution_compute(e);
            uint64_t t1 = wall_ns();
            if (rc) { p->Execution_free(e); line(r, "  TPU Gate: compute err %d at iter %d\n", rc, it); goto tpu_done; }
            if (it >= GATE_WARMUP) {
                double ms = (double)(t1 - t0) / 1e6;
                wall_sum_ms += ms;
                if (ms < tpu_min_ms) tpu_min_ms = ms;
                if (timing_ok) {
                    uint64_t hw = UINT64_MAX, drv = UINT64_MAX;
                    if (p->get_duration(e, 0, &hw) == 0 && hw != UINT64_MAX && hw > 0) { hw_sum_ms += (double)hw / 1e6; hw_cnt++; }
                    if (p->get_duration(e, 1, &drv) == 0 && drv != UINT64_MAX && drv > 0) { drv_sum_ms += (double)drv / 1e6; drv_cnt++; }
                }
            }
            p->Execution_free(e);
        }
        tpu_mean_ms = wall_sum_ms / (double)GATE_ITERS;
        line(r, "  TPU  compile: %.1f ms | wall mean %.3f ms (min %.3f ms), %.1f GOPS\n",
             compile_ms, tpu_mean_ms, tpu_min_ms, gops_per_run / (tpu_mean_ms / 1e3));
        if (hw_cnt > 0) line(r, "  TPU  driver ON_HARDWARE mean: %.3f ms (%d/%d)\n", hw_sum_ms / hw_cnt, hw_cnt, GATE_ITERS);
        else line(r, "  TPU  driver ON_HARDWARE: unavailable\n");
        if (drv_cnt > 0) line(r, "  TPU  driver IN_DRIVER mean:   %.3f ms (%d/%d)\n", drv_sum_ms / drv_cnt, drv_cnt, GATE_ITERS);
        line(r, "  TPU  sample out[0..3]: %u %u %u %u\n", o_u8[0], o_u8[1], o_u8[2], o_u8[3]);
tpu_done:
        if (c) p->Compilation_free(c);
        if (m) p->Model_free(m);
#undef GCHECK
    }

    /* 2. 4-thread Arm64 NEON sdot reference pinned to cpu4..7 */
    double neon_mean_ms = 0.0, neon_min_ms = 1e9;
    {
        double wall_sum_ms = 0.0;
        for (int it = 0; it < GATE_WARMUP + GATE_ITERS; it++) {
            pthread_t th[GATE_THREADS];
            NeonJob jobs[GATE_THREADS];
            int chunk = GATE_M / GATE_THREADS;
            uint64_t t0 = wall_ns();
            for (int t = 0; t < GATE_THREADS; t++) {
                jobs[t].a = a_s8;
                jobs[t].w = w_s8;
                jobs[t].bias = bias;
                jobs[t].out = o_s32;
                jobs[t].m_start = t * chunk;
                jobs[t].m_end = (t == GATE_THREADS - 1) ? GATE_M : (t + 1) * chunk;
                jobs[t].pin_cpu = 4 + t;
                pthread_create(&th[t], NULL, neon_ffn_worker, &jobs[t]);
            }
            for (int t = 0; t < GATE_THREADS; t++) pthread_join(th[t], NULL);
            uint64_t t1 = wall_ns();
            if (it >= GATE_WARMUP) {
                double ms = (double)(t1 - t0) / 1e6;
                wall_sum_ms += ms;
                if (ms < neon_min_ms) neon_min_ms = ms;
            }
        }
        neon_mean_ms = wall_sum_ms / (double)GATE_ITERS;
        line(r, "  NEON 4t (cpu4-7) wall mean %.3f ms (min %.3f ms), %.1f GOPS\n",
             neon_mean_ms, neon_min_ms, gops_per_run / (neon_mean_ms / 1e3));
        line(r, "  NEON sample out[0..3]: %d %d %d %d\n", o_s32[0], o_s32[1], o_s32[2], o_s32[3]);
    }
    if (tpu_mean_ms > 0.0 && neon_mean_ms > 0.0) {
        line(r, "  SPEEDUP (NEON_mean / TPU_mean): %.2fx\n", neon_mean_ms / tpu_mean_ms);
    }

free_bufs:
    free(a_u8); free(w_u8); free(bias); free(o_u8);
    free(a_s8); free(w_s8); free(o_s32);
}

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#ifndef MFD_CLOEXEC
#define MFD_CLOEXEC 0x0001U
#endif

static int (*g_ashmem_create)(const char *, size_t) = NULL;
static int probe_memfd_create(const char *name, size_t size, void **out_map) {
    if (!g_ashmem_create) {
        void *alib = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
        if (alib) {
            void *sym = dlsym(alib, "ASharedMemory_create");
            if (sym) memcpy(&g_ashmem_create, &sym, sizeof(sym));
        }
    }
    long pagesz = sysconf(_SC_PAGESIZE);
    if (pagesz <= 0) pagesz = 4096;
    size_t aligned = (size + (size_t)pagesz - 1) & ~((size_t)pagesz - 1);
    int fd = g_ashmem_create ? g_ashmem_create(name, aligned) : (int)syscall(__NR_memfd_create, name, MFD_CLOEXEC);
    if (fd < 0) return -1;
    if (!g_ashmem_create && ftruncate(fd, (off_t)aligned) != 0) { close(fd); return -1; }
    void *map = mmap(NULL, aligned, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) { close(fd); return -1; }
    *out_map = map;
    return fd;
}

static size_t read_kb_field(const char *path, const char *key) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char buf[256];
    size_t klen = strlen(key);
    size_t val = 0;
    while (fgets(buf, sizeof(buf), f)) {
        if (strncmp(buf, key, klen) == 0) {
            unsigned long v = 0;
            if (sscanf(buf + klen, "%lu", &v) == 1) val = (size_t)v;
            break;
        }
    }
    fclose(f);
    return val;
}

typedef struct {
    const int8_t *a;
    const int8_t *w;
    const int32_t *bias;
    int32_t *out;
    int m_start, m_end, K, N, pin_cpu;
} NeonTileJob;

static void *neon_tile_worker(void *arg) {
    NeonTileJob *j = (NeonTileJob *)arg;
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(j->pin_cpu, &set);
    sched_setaffinity(0, sizeof(set), &set);
    const int K = j->K, N = j->N;
    for (int m = j->m_start; m < j->m_end; m++) {
        const int8_t *arow = j->a + (size_t)m * K;
        int32_t *orow = j->out + (size_t)m * N;
        for (int n = 0; n < N; n += 4) {
            const int8_t *w0 = j->w + (size_t)(n + 0) * K;
            const int8_t *w1 = j->w + (size_t)(n + 1) * K;
            const int8_t *w2 = j->w + (size_t)(n + 2) * K;
            const int8_t *w3 = j->w + (size_t)(n + 3) * K;
            int32x4_t acc0 = vdupq_n_s32(0), acc1 = vdupq_n_s32(0);
            int32x4_t acc2 = vdupq_n_s32(0), acc3 = vdupq_n_s32(0);
            for (int k = 0; k < K; k += 16) {
                int8x16_t va = vld1q_s8(arow + k);
                acc0 = vdotq_s32(acc0, va, vld1q_s8(w0 + k));
                acc1 = vdotq_s32(acc1, va, vld1q_s8(w1 + k));
                acc2 = vdotq_s32(acc2, va, vld1q_s8(w2 + k));
                acc3 = vdotq_s32(acc3, va, vld1q_s8(w3 + k));
            }
            orow[n + 0] = vaddvq_s32(acc0) + j->bias[n + 0];
            orow[n + 1] = vaddvq_s32(acc1) + j->bias[n + 1];
            orow[n + 2] = vaddvq_s32(acc2) + j->bias[n + 2];
            orow[n + 3] = vaddvq_s32(acc3) + j->bias[n + 3];
        }
    }
    return NULL;
}

static void check_compile_variant(const Api *p, Report *r, const Device *d, const char *label,
                                  int32_t op, uint32_t n_ops, const Operand *ops,
                                  const void *const *vals, const size_t *vsz,
                                  int symm_idx, const ANeuralNetworksSymmPerChannelQuantParams *symm,
                                  uint32_t n_in, const uint32_t *ins,
                                  uint32_t n_op_in, const uint32_t *op_ins,
                                  uint32_t n_out, const uint32_t *outs) {
    const Device *only[] = {d};
    Model *m = NULL; Compilation *c = NULL;
    bool supported = false;
    int rc = p->Model_create(&m);
    if (rc) { line(r, "  %-42s: Model_create err %d\n", label, rc); goto out; }
    for (uint32_t i = 0; i < n_ops; i++) {
        if ((rc = p->Model_addOperand(m, &ops[i]))) { line(r, "  %-42s: addOpd[%u] err %d\n", label, i, rc); goto out; }
        if ((int)i == symm_idx && symm && p->model_set_symm_per_ch) {
            if ((rc = p->model_set_symm_per_ch(m, (int32_t)i, symm))) {
                line(r, "  %-42s: setSymmPerCh[%u] err %d\n", label, i, rc); goto out;
            }
        }
        if (vals && vals[i] && vsz && vsz[i]) {
            if ((rc = p->Model_setOperandValue(m, (int32_t)i, vals[i], vsz[i]))) {
                line(r, "  %-42s: setVal[%u] err %d\n", label, i, rc); goto out;
            }
        }
    }
    if ((rc = p->Model_addOperation(m, op, n_op_in, op_ins, n_out, outs))) {
        line(r, "  %-42s: addOp err %d\n", label, rc); goto out;
    }
    if ((rc = p->Model_identifyInputsAndOutputs(m, n_in, ins, n_out, outs))) {
        line(r, "  %-42s: idIO err %d\n", label, rc); goto out;
    }
    if ((rc = p->Model_finish(m))) {
        line(r, "  %-42s: finish err %d\n", label, rc); goto out;
    }
    if ((rc = p->Model_getSupportedOperationsForDevices(m, only, 1, &supported))) {
        line(r, "  %-42s: getSup err %d\n", label, rc); goto out;
    }
    if (!supported) { line(r, "  %-42s: UNSUPPORTED\n", label); goto out; }
    uint64_t t0 = wall_ns();
    rc = p->Compilation_createForDevices(m, only, 1, &c);
    if (!rc) rc = p->Compilation_finish(c);
    uint64_t t1 = wall_ns();
    if (rc) line(r, "  %-42s: COMPILE FAIL (%d)\n", label, rc);
    else line(r, "  %-42s: COMPILED OK (%.1f ms)\n", label, (double)(t1 - t0) / 1e6);
out:
    if (c) p->Compilation_free(c);
    if (m) p->Model_free(m);
}

static void check_chain_variant(const Api *p, Report *r, const Device *d, const char *label,
                                bool use_quantize_in, bool use_conv1x1, bool use_dequant_out) {
    const uint32_t M = 64, K = 128, N = 128;
    const Device *only[] = {d};
    Model *m = NULL; Compilation *c = NULL;
    int8_t *w_s8 = calloc((size_t)N * K, 1);
    uint8_t *w_u8 = calloc((size_t)N * K, 1);
    int32_t *bias = calloc(N, sizeof(int32_t));
    float *scales = malloc(N * sizeof(float));
    if (!w_s8 || !w_u8 || !bias || !scales) goto out;
    memset(w_u8, 128, (size_t)N * K);
    for (uint32_t i = 0; i < N; i++) scales[i] = 0.01f;

    const int32_t act = ANEURALNETWORKS_FUSED_NONE, pad = ANEURALNETWORKS_PADDING_VALID, st1 = 1;
    const Operand scalar_i32 = {ANEURALNETWORKS_INT32, 0, NULL, 0, 0};
    const uint32_t d_x2[] = {M, K}, d_w2[] = {N, K}, d_y2[] = {M, N};
    const uint32_t d_x4[] = {1, 1, M, K}, d_w4[] = {N, 1, 1, K}, d_y4[] = {1, 1, M, N};
    const uint32_t d_b[] = {N};

    int rc = p->Model_create(&m);
    if (rc) goto out;
    int32_t idx_cur = 0;
    uint32_t opd_x_f = 0, opd_x_q = 0, opd_mid_q = 0, opd_out_f = 0;
    if (use_quantize_in) {
        Operand op_xf = {ANEURALNETWORKS_TENSOR_FLOAT32, use_conv1x1 ? 4u : 2u, use_conv1x1 ? d_x4 : d_x2, 0, 0};
        p->Model_addOperand(m, &op_xf); opd_x_f = (uint32_t)idx_cur++;
    }
    Operand op_xq = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM, use_conv1x1 ? 4u : 2u, use_conv1x1 ? d_x4 : d_x2, 0.02f, 128};
    p->Model_addOperand(m, &op_xq); opd_x_q = (uint32_t)idx_cur++;

    uint32_t opd_w = (uint32_t)idx_cur++;
    Operand op_w = use_conv1x1
        ? (Operand){ANEURALNETWORKS_TENSOR_QUANT8_SYMM_PER_CHANNEL, 4, d_w4, 0.0f, 0}
        : (Operand){ANEURALNETWORKS_TENSOR_QUANT8_ASYMM, 2, d_w2, 0.02f, 128};
    p->Model_addOperand(m, &op_w);
    if (use_conv1x1) {
        ANeuralNetworksSymmPerChannelQuantParams sp = {0, N, scales};
        p->model_set_symm_per_ch(m, (int32_t)opd_w, &sp);
        p->Model_setOperandValue(m, (int32_t)opd_w, w_s8, (size_t)N * K);
    } else {
        p->Model_setOperandValue(m, (int32_t)opd_w, w_u8, (size_t)N * K);
    }

    uint32_t opd_b = (uint32_t)idx_cur++;
    Operand op_b = {ANEURALNETWORKS_TENSOR_INT32, 1, d_b, use_conv1x1 ? 0.0f : 0.0004f, 0};
    p->Model_addOperand(m, &op_b);
    p->Model_setOperandValue(m, (int32_t)opd_b, bias, (size_t)N * sizeof(int32_t));

    uint32_t opd_pad = 0, opd_s1 = 0, opd_s2 = 0, opd_act = 0;
    if (use_conv1x1) {
        opd_pad = (uint32_t)idx_cur++; p->Model_addOperand(m, &scalar_i32); p->Model_setOperandValue(m, (int32_t)opd_pad, &pad, sizeof(pad));
        opd_s1  = (uint32_t)idx_cur++; p->Model_addOperand(m, &scalar_i32); p->Model_setOperandValue(m, (int32_t)opd_s1,  &st1, sizeof(st1));
        opd_s2  = (uint32_t)idx_cur++; p->Model_addOperand(m, &scalar_i32); p->Model_setOperandValue(m, (int32_t)opd_s2,  &st1, sizeof(st1));
    }
    opd_act = (uint32_t)idx_cur++; p->Model_addOperand(m, &scalar_i32); p->Model_setOperandValue(m, (int32_t)opd_act, &act, sizeof(act));

    Operand op_yq = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM, use_conv1x1 ? 4u : 2u, use_conv1x1 ? d_y4 : d_y2, 0.1f, 128};
    p->Model_addOperand(m, &op_yq); opd_mid_q = (uint32_t)idx_cur++;

    if (use_dequant_out) {
        Operand op_yf = {ANEURALNETWORKS_TENSOR_FLOAT32, use_conv1x1 ? 4u : 2u, use_conv1x1 ? d_y4 : d_y2, 0, 0};
        p->Model_addOperand(m, &op_yf); opd_out_f = (uint32_t)idx_cur++;
    }

    uint32_t n_model_ops = 0;
    if (use_quantize_in) {
        uint32_t qi[] = {opd_x_f}, qo[] = {opd_x_q};
        p->Model_addOperation(m, ANEURALNETWORKS_QUANTIZE, 1, qi, 1, qo);
        n_model_ops++;
    }
    if (use_conv1x1) {
        uint32_t ci[] = {opd_x_q, opd_w, opd_b, opd_pad, opd_s1, opd_s2, opd_act}, co[] = {opd_mid_q};
        p->Model_addOperation(m, ANEURALNETWORKS_CONV_2D, 7, ci, 1, co);
    } else {
        uint32_t fi[] = {opd_x_q, opd_w, opd_b, opd_act}, fo[] = {opd_mid_q};
        p->Model_addOperation(m, ANEURALNETWORKS_FULLY_CONNECTED, 4, fi, 1, fo);
    }
    n_model_ops++;
    if (use_dequant_out) {
        uint32_t di[] = {opd_mid_q}, do_[] = {opd_out_f};
        p->Model_addOperation(m, ANEURALNETWORKS_DEQUANTIZE, 1, di, 1, do_);
        n_model_ops++;
    }

    uint32_t model_in[] = {use_quantize_in ? opd_x_f : opd_x_q};
    uint32_t model_out[] = {use_dequant_out ? opd_out_f : opd_mid_q};
    rc = p->Model_identifyInputsAndOutputs(m, 1, model_in, 1, model_out);
    if (!rc) rc = p->Model_finish(m);
    if (rc) { line(r, "  %-42s: finish err %d\n", label, rc); goto out; }
    bool sup[4] = {false, false, false, false};
    rc = p->Model_getSupportedOperationsForDevices(m, only, 1, sup);
    if (rc) { line(r, "  %-42s: getSup err %d\n", label, rc); goto out; }
    int n_sup = 0;
    for (uint32_t i = 0; i < n_model_ops; i++) n_sup += sup[i] ? 1 : 0;
    if (n_sup < (int)n_model_ops) {
        line(r, "  %-42s: PARTIAL/UNSUP (%d/%u ops: %d,%d,%d)\n", label, n_sup, n_model_ops, sup[0], sup[1], sup[2]);
        goto out;
    }
    rc = p->Compilation_createForDevices(m, only, 1, &c);
    if (!rc) rc = p->Compilation_finish(c);
    if (rc) line(r, "  %-42s: COMPILE FAIL (%d)\n", label, rc);
    else line(r, "  %-42s: COMPILED OK (ALL %u ops)\n", label, n_model_ops);
out:
    if (c) p->Compilation_free(c);
    if (m) p->Model_free(m);
    free(w_s8); free(w_u8); free(bias); free(scales);
}

static double bench_neon_tile(int M, int K, int N, const int8_t *a_s8, const int8_t *w_s8, const int32_t *bias, int32_t *o_s32, int warmup, int iters) {
    double sum = 0.0;
    for (int it = 0; it < warmup + iters; it++) {
        pthread_t th[4];
        NeonTileJob jobs[4];
        int chunk = M / 4;
        uint64_t t0 = wall_ns();
        for (int t = 0; t < 4; t++) {
            jobs[t] = (NeonTileJob){a_s8, w_s8, bias, o_s32, t * chunk, (t == 3) ? M : (t + 1) * chunk, K, N, 4 + t};
            pthread_create(&th[t], NULL, neon_tile_worker, &jobs[t]);
        }
        for (int t = 0; t < 4; t++) pthread_join(th[t], NULL);
        uint64_t t1 = wall_ns();
        if (it >= warmup) sum += (double)(t1 - t0) / 1e6;
    }
    return sum / (double)iters;
}

static float frand_sym(uint32_t *rng) {
    *rng = (*rng) * 1664525u + 1013904223u;
    return ((float)((*rng >> 8) & 0x00ffffffu) / (float)0x00ffffffu) * 2.0f - 1.0f;
}

static void probe_edgetpu_transport_tile(const Api *p, Report *r, const Device *d,
                                         uint32_t M, uint32_t K, uint32_t N, bool use_conv1x1) {
    const size_t a_sz = (size_t)M * K;
    const size_t w_sz = (size_t)N * K;
    const size_t o_sz = (size_t)M * N;
    const int warmup = 3, iters = 15;
    const double gops = (2.0 * (double)M * (double)K * (double)N) / 1e9;

    uint8_t *a_u8 = malloc(a_sz);
    uint8_t *w_u8 = malloc(w_sz);
    int8_t  *a_s8 = malloc(a_sz);
    int8_t  *w_s8 = malloc(w_sz);
    int32_t *bias = calloc(N, sizeof(int32_t));
    uint8_t *o_u8 = malloc(o_sz);
    int32_t *o_s32 = malloc(o_sz * sizeof(int32_t));
    float   *scales = malloc(N * sizeof(float));
    if (!a_u8 || !w_u8 || !a_s8 || !w_s8 || !bias || !o_u8 || !o_s32 || !scales) goto out;

    uint32_t rng = 0x9e3779b9u ^ (M * 17u + K * 31u + N);
    for (size_t i = 0; i < a_sz; i++) { rng = rng * 1664525u + 1013904223u; int8_t v = (int8_t)((rng >> 24) & 0x3f) - 32; a_s8[i] = v; a_u8[i] = (uint8_t)(128 + v); }
    for (size_t i = 0; i < w_sz; i++) { rng = rng * 1664525u + 1013904223u; int8_t v = (int8_t)((rng >> 24) & 0x3f) - 32; w_s8[i] = v; w_u8[i] = (uint8_t)(128 + v); }
    for (uint32_t i = 0; i < N; i++) scales[i] = 0.02f;

    const Device *only[] = {d};
    Model *m = NULL; Compilation *c = NULL; Burst *b = NULL;
    void *in_map = NULL, *out_map = NULL;
    int in_fd = -1, out_fd = -1;
    Memory *in_mem = NULL, *out_mem = NULL;
    int rc = p->Model_create(&m);
    if (rc) goto out;

    const int32_t act = ANEURALNETWORKS_FUSED_NONE, pad = ANEURALNETWORKS_PADDING_VALID, st1 = 1;
    const Operand scalar_i32 = {ANEURALNETWORKS_INT32, 0, NULL, 0, 0};
    const uint32_t d_x2[] = {M, K}, d_w2[] = {N, K}, d_y2[] = {M, N};
    const uint32_t d_x4[] = {1, 1, M, K}, d_w4[] = {N, 1, 1, K}, d_y4[] = {1, 1, M, N}, d_b[] = {N};

    if (use_conv1x1) {
        Operand ox = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM, 4, d_x4, 0.02f, 128};
        Operand ow = {ANEURALNETWORKS_TENSOR_QUANT8_SYMM_PER_CHANNEL, 4, d_w4, 0.0f, 0};
        Operand ob = {ANEURALNETWORKS_TENSOR_INT32, 1, d_b, 0.0f, 0};
        Operand oy = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM, 4, d_y4, 0.1f, 128};
        p->Model_addOperand(m, &ox);
        p->Model_addOperand(m, &ow);
        ANeuralNetworksSymmPerChannelQuantParams sp = {0, N, scales};
        p->model_set_symm_per_ch(m, 1, &sp);
        p->Model_setOperandValue(m, 1, w_s8, w_sz);
        p->Model_addOperand(m, &ob);
        p->Model_setOperandValue(m, 2, bias, (size_t)N * sizeof(int32_t));
        p->Model_addOperand(m, &scalar_i32); p->Model_setOperandValue(m, 3, &pad, sizeof(pad));
        p->Model_addOperand(m, &scalar_i32); p->Model_setOperandValue(m, 4, &st1, sizeof(st1));
        p->Model_addOperand(m, &scalar_i32); p->Model_setOperandValue(m, 5, &st1, sizeof(st1));
        p->Model_addOperand(m, &scalar_i32); p->Model_setOperandValue(m, 6, &act, sizeof(act));
        p->Model_addOperand(m, &oy);
        uint32_t op_in[] = {0,1,2,3,4,5,6}, op_out[] = {7}, m_in[] = {0}, m_out[] = {7};
        p->Model_addOperation(m, ANEURALNETWORKS_CONV_2D, 7, op_in, 1, op_out);
        p->Model_identifyInputsAndOutputs(m, 1, m_in, 1, m_out);
    } else {
        Operand ox = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM, 2, d_x2, 0.02f, 128};
        Operand ow = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM, 2, d_w2, 0.02f, 128};
        Operand ob = {ANEURALNETWORKS_TENSOR_INT32, 1, d_b, 0.0004f, 0};
        Operand oy = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM, 2, d_y2, 0.1f, 128};
        p->Model_addOperand(m, &ox);
        p->Model_addOperand(m, &ow); p->Model_setOperandValue(m, 1, w_u8, w_sz);
        p->Model_addOperand(m, &ob); p->Model_setOperandValue(m, 2, bias, (size_t)N * sizeof(int32_t));
        p->Model_addOperand(m, &scalar_i32); p->Model_setOperandValue(m, 3, &act, sizeof(act));
        p->Model_addOperand(m, &oy);
        uint32_t op_in[] = {0,1,2,3}, op_out[] = {4}, m_in[] = {0}, m_out[] = {4};
        p->Model_addOperation(m, ANEURALNETWORKS_FULLY_CONNECTED, 4, op_in, 1, op_out);
        p->Model_identifyInputsAndOutputs(m, 1, m_in, 1, m_out);
    }
    if ((rc = p->Model_finish(m))) { line(r, "  [%u,%u,%u] %s finish err %d\n", M, K, N, use_conv1x1?"CONV1x1":"FC", rc); goto cleanup_nn; }
    bool sup = false;
    if ((rc = p->Model_getSupportedOperationsForDevices(m, only, 1, &sup)) || !sup) {
        line(r, "  [%u,%u,%u] %s unsupported (rc=%d)\n", M, K, N, use_conv1x1?"CONV1x1":"FC", rc);
        goto cleanup_nn;
    }
    uint64_t cs = wall_ns();
    rc = p->Compilation_createForDevices(m, only, 1, &c);
    if (!rc && p->comp_set_preference) p->comp_set_preference(c, ANEURALNETWORKS_PREFER_SUSTAINED_SPEED);
    if (!rc) rc = p->Compilation_finish(c);
    double compile_ms = (double)(wall_ns() - cs) / 1e6;
    if (rc) { line(r, "  [%u,%u,%u] %s compile err %d\n", M, K, N, use_conv1x1?"CONV1x1":"FC", rc); goto cleanup_nn; }

    /* One-shot compute */
    double oneshot_sum = 0.0;
    for (int it = 0; it < warmup + iters; it++) {
        Execution *e = NULL;
        p->Execution_create(c, &e);
        p->Execution_setInput(e, 0, NULL, a_u8, a_sz);
        p->Execution_setOutput(e, 0, NULL, o_u8, o_sz);
        uint64_t t0 = wall_ns();
        rc = p->Execution_compute(e);
        uint64_t t1 = wall_ns();
        p->Execution_free(e);
        if (rc) { line(r, "  oneshot err %d\n", rc); goto cleanup_nn; }
        if (it >= warmup) oneshot_sum += (double)(t1 - t0) / 1e6;
    }
    double oneshot_ms = oneshot_sum / iters;

    /* Burst + memfd */
    double burst_fresh_ms = -1.0, burst_reuse_ms = -1.0;
    if (p->burst_create && p->exec_burst_compute && p->mem_create_from_fd && p->exec_set_input_mem && p->exec_set_output_mem) {
        in_fd = probe_memfd_create("tpu_in", a_sz, &in_map);
        out_fd = probe_memfd_create("tpu_out", o_sz, &out_map);
        if (in_fd >= 0 && out_fd >= 0) {
            memcpy(in_map, a_u8, a_sz);
            long ps = sysconf(_SC_PAGESIZE); if (ps <= 0) ps = 4096;
            size_t a_al = (a_sz + (size_t)ps - 1) & ~((size_t)ps - 1);
            size_t o_al = (o_sz + (size_t)ps - 1) & ~((size_t)ps - 1);
            if (!p->mem_create_from_fd(a_al, PROT_READ | PROT_WRITE, in_fd, 0, &in_mem) &&
                !p->mem_create_from_fd(o_al, PROT_READ | PROT_WRITE, out_fd, 0, &out_mem) &&
                !p->burst_create(c, &b)) {
                double sum = 0.0;
                int ok = 1;
                for (int it = 0; it < warmup + iters; it++) {
                    Execution *e = NULL;
                    if (p->Execution_create(c, &e) ||
                        p->exec_set_input_mem(e, 0, NULL, in_mem, 0, a_sz) ||
                        p->exec_set_output_mem(e, 0, NULL, out_mem, 0, o_sz)) {
                        if (e) p->Execution_free(e);
                        ok = 0; break;
                    }
                    uint64_t t0 = wall_ns();
                    rc = p->exec_burst_compute(e, b);
                    uint64_t t1 = wall_ns();
                    p->Execution_free(e);
                    if (rc) { ok = 0; break; }
                    if (it >= warmup) sum += (double)(t1 - t0) / 1e6;
                }
                if (ok) burst_fresh_ms = sum / iters;

                /* Reusable execution + burst */
                if (p->exec_set_reusable) {
                    Execution *re = NULL;
                    if (!p->Execution_create(c, &re) &&
                        !p->exec_set_reusable(re, true) &&
                        !p->exec_set_input_mem(re, 0, NULL, in_mem, 0, a_sz) &&
                        !p->exec_set_output_mem(re, 0, NULL, out_mem, 0, o_sz)) {
                        sum = 0.0; ok = 1;
                        for (int it = 0; it < warmup + iters; it++) {
                            uint64_t t0 = wall_ns();
                            rc = p->exec_burst_compute(re, b);
                            uint64_t t1 = wall_ns();
                            if (rc) { ok = 0; break; }
                            if (it >= warmup) sum += (double)(t1 - t0) / 1e6;
                        }
                        if (ok) burst_reuse_ms = sum / iters;
                    }
                    if (re) p->Execution_free(re);
                }
            }
        }
    }

    double neon_ms = bench_neon_tile((int)M, (int)K, (int)N, a_s8, w_s8, bias, o_s32, 2, 10);
    double best_tpu = oneshot_ms;
    if (burst_fresh_ms > 0.0 && burst_fresh_ms < best_tpu) best_tpu = burst_fresh_ms;
    if (burst_reuse_ms > 0.0 && burst_reuse_ms < best_tpu) best_tpu = burst_reuse_ms;
    line(r, "  %-7s [%3u,%4u]x[%4u,%4u] (%.2fG) comp=%5.0fms | 1shot=%6.3f burst=%6.3f reuse=%6.3f | NEON=%6.2fms | %.2fx (%.0f GOPS)\n",
         use_conv1x1 ? "CONV1x1" : "FC", M, K, N, K, gops, compile_ms,
         oneshot_ms, burst_fresh_ms, burst_reuse_ms, neon_ms,
         neon_ms / best_tpu, gops / (best_tpu / 1e3));

cleanup_nn:
    if (b && p->burst_free) p->burst_free(b);
    if (c) p->Compilation_free(c);
    if (m) p->Model_free(m);
    if (in_mem && p->mem_free) p->mem_free(in_mem);
    if (out_mem && p->mem_free) p->mem_free(out_mem);
    if (in_map) { long ps = sysconf(_SC_PAGESIZE); munmap(in_map, (a_sz + (size_t)ps - 1) & ~((size_t)ps - 1)); }
    if (out_map) { long ps = sysconf(_SC_PAGESIZE); munmap(out_map, (o_sz + (size_t)ps - 1) & ~((size_t)ps - 1)); }
    if (in_fd >= 0) close(in_fd);
    if (out_fd >= 0) close(out_fd);
out:
    free(a_u8); free(w_u8); free(a_s8); free(w_s8); free(bias); free(o_u8); free(o_s32); free(scales);
}

static void probe_caching_and_capacity(const Api *p, Report *r, const Device *d) {
    line(r, "\n  --- 1C. Compilation Caching (setCaching) ---\n");
    const uint32_t M = 256, K = 1024, N = 4096;
    const size_t w_sz = (size_t)N * K;
    const size_t a_sz = (size_t)M * K;
    const size_t o_sz = (size_t)M * N;
    int8_t *w_s8 = malloc(w_sz);
    int32_t *bias = calloc(N, sizeof(int32_t));
    float *scales = malloc(N * sizeof(float));
    if (!w_s8 || !bias || !scales) { free(w_s8); free(bias); free(scales); return; }
    uint32_t rng = 0x55aa1234u;
    for (size_t i = 0; i < w_sz; i++) { rng = rng * 1664525u + 1013904223u; w_s8[i] = (int8_t)((rng >> 24) & 0x7f) - 64; }
    for (uint32_t i = 0; i < N; i++) scales[i] = 0.01f;

    const char *cache_dir = "/data/user/0/org.swordintel.pixelprobe/code_cache/tpu_probe_cache";
    mkdir("/data/user/0/org.swordintel.pixelprobe/code_cache", 0700);
    mkdir(cache_dir, 0700);
    uint8_t token[32];
    for (int i = 0; i < 32; i++) token[i] = (uint8_t)(0xA0 + i);
    const Device *only[] = {d};
    const int32_t act = ANEURALNETWORKS_FUSED_NONE, pad = ANEURALNETWORKS_PADDING_VALID, st1 = 1;
    const Operand scalar_i32 = {ANEURALNETWORKS_INT32, 0, NULL, 0, 0};
    const uint32_t d_x4[] = {1, 1, M, K}, d_w4[] = {N, 1, 1, K}, d_y4[] = {1, 1, M, N}, d_b[] = {N};

    if (p->comp_set_caching && p->model_set_symm_per_ch) {
        double c_ms[2] = {-1, -1};
        for (int pass = 0; pass < 2; pass++) {
            Model *m = NULL; Compilation *c = NULL;
            p->Model_create(&m);
            Operand ox = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM, 4, d_x4, 1.0f/127.0f, 128};
            Operand ow = {ANEURALNETWORKS_TENSOR_QUANT8_SYMM_PER_CHANNEL, 4, d_w4, 0.0f, 0};
            Operand ob = {ANEURALNETWORKS_TENSOR_INT32, 1, d_b, 0.0f, 0};
            Operand oy = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM, 4, d_y4, 0.1f, 128};
            p->Model_addOperand(m, &ox);
            p->Model_addOperand(m, &ow);
            ANeuralNetworksSymmPerChannelQuantParams sp = {0, N, scales};
            p->model_set_symm_per_ch(m, 1, &sp);
            p->Model_setOperandValue(m, 1, w_s8, w_sz);
            p->Model_addOperand(m, &ob);
            p->Model_setOperandValue(m, 2, bias, (size_t)N * sizeof(int32_t));
            p->Model_addOperand(m, &scalar_i32); p->Model_setOperandValue(m, 3, &pad, sizeof(pad));
            p->Model_addOperand(m, &scalar_i32); p->Model_setOperandValue(m, 4, &st1, sizeof(st1));
            p->Model_addOperand(m, &scalar_i32); p->Model_setOperandValue(m, 5, &st1, sizeof(st1));
            p->Model_addOperand(m, &scalar_i32); p->Model_setOperandValue(m, 6, &act, sizeof(act));
            p->Model_addOperand(m, &oy);
            uint32_t op_in[] = {0,1,2,3,4,5,6}, op_out[] = {7}, m_in[] = {0}, m_out[] = {7};
            p->Model_addOperation(m, ANEURALNETWORKS_CONV_2D, 7, op_in, 1, op_out);
            p->Model_identifyInputsAndOutputs(m, 1, m_in, 1, m_out);
            p->Model_finish(m);
            uint64_t t0 = wall_ns();
            int rc = p->Compilation_createForDevices(m, only, 1, &c);
            int crc = (!rc) ? p->comp_set_caching(c, cache_dir, token) : rc;
            if (!rc) rc = p->Compilation_finish(c);
            uint64_t t1 = wall_ns();
            if (rc) line(r, "  cache pass %d: FAIL (rc=%d, setCache=%d)\n", pass, rc, crc);
            else c_ms[pass] = (double)(t1 - t0) / 1e6;
            if (c) p->Compilation_free(c);
            if (m) p->Model_free(m);
        }
        line(r, "  CONV1x1 [256,1024]x[4096,1024]: cold=%.1f ms | warm_cached=%.1f ms (%.1fx faster)\n",
             c_ms[0], c_ms[1], c_ms[1] > 0.0 ? c_ms[0] / c_ms[1] : 0.0);
    }

    /* 1D. Multi-layer capacity + RSS stress test (32 layers x 4 MB = 128 MB raw weights) */
    line(r, "\n  --- 1D. Multi-Layer Capacity & RAM Test (32 x [256,1024]x[4096,1024]) ---\n");
    const int n_layers = 32;
    size_t rss0 = read_kb_field("/proc/self/status", "VmRSS:");
    size_t avail0 = read_kb_field("/proc/meminfo", "MemAvailable:");
    long ps = sysconf(_SC_PAGESIZE); if (ps <= 0) ps = 4096;
    size_t layer_stride = (w_sz + (size_t)ps - 1) & ~((size_t)ps - 1);
    size_t slab_sz = layer_stride * (size_t)n_layers;
    void *slab_map = NULL;
    int slab_fd = probe_memfd_create("tpu_weights_slab", slab_sz, &slab_map);
    Memory *slab_mem = NULL;
    uint8_t *io_in = calloc(a_sz, 1), *io_out = calloc(o_sz, 1);
    Model *ms[32] = {0}; Compilation *cs[32] = {0}; Burst *bs[32] = {0};
    int compiled = 0, executed = 0;
    if (slab_fd >= 0 && p->mem_create_from_fd && p->model_set_op_val_mem && io_in && io_out &&
        !p->mem_create_from_fd(slab_sz, PROT_READ | PROT_WRITE, slab_fd, 0, &slab_mem)) {
        for (int i = 0; i < n_layers; i++) {
            uint8_t *dst = (uint8_t *)slab_map + (size_t)i * layer_stride;
            memcpy(dst, w_s8, w_sz);
            dst[0] = (uint8_t)(i + 1);
        }
        uint64_t t0 = wall_ns();
        for (int i = 0; i < n_layers; i++) {
            Operand ox = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM, 4, d_x4, 1.0f/127.0f, 128};
            Operand ow = {ANEURALNETWORKS_TENSOR_QUANT8_SYMM_PER_CHANNEL, 4, d_w4, 0.0f, 0};
            Operand ob = {ANEURALNETWORKS_TENSOR_INT32, 1, d_b, 0.0f, 0};
            Operand oy = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM, 4, d_y4, 0.1f, 128};
            if (p->Model_create(&ms[i])) break;
            p->Model_addOperand(ms[i], &ox);
            p->Model_addOperand(ms[i], &ow);
            ANeuralNetworksSymmPerChannelQuantParams sp = {0, N, scales};
            p->model_set_symm_per_ch(ms[i], 1, &sp);
            p->model_set_op_val_mem(ms[i], 1, slab_mem, (size_t)i * layer_stride, w_sz);
            p->Model_addOperand(ms[i], &ob);
            p->Model_setOperandValue(ms[i], 2, bias, (size_t)N * sizeof(int32_t));
            p->Model_addOperand(ms[i], &scalar_i32); p->Model_setOperandValue(ms[i], 3, &pad, sizeof(pad));
            p->Model_addOperand(ms[i], &scalar_i32); p->Model_setOperandValue(ms[i], 4, &st1, sizeof(st1));
            p->Model_addOperand(ms[i], &scalar_i32); p->Model_setOperandValue(ms[i], 5, &st1, sizeof(st1));
            p->Model_addOperand(ms[i], &scalar_i32); p->Model_setOperandValue(ms[i], 6, &act, sizeof(act));
            p->Model_addOperand(ms[i], &oy);
            uint32_t op_in[] = {0,1,2,3,4,5,6}, op_out[] = {7}, m_in[] = {0}, m_out[] = {7};
            p->Model_addOperation(ms[i], ANEURALNETWORKS_CONV_2D, 7, op_in, 1, op_out);
            p->Model_identifyInputsAndOutputs(ms[i], 1, m_in, 1, m_out);
            p->Model_finish(ms[i]);
            if (p->Compilation_createForDevices(ms[i], only, 1, &cs[i])) break;
            if (p->comp_set_preference) p->comp_set_preference(cs[i], ANEURALNETWORKS_PREFER_SUSTAINED_SPEED);
            if (p->Compilation_finish(cs[i])) break;
            if (p->burst_create) p->burst_create(cs[i], &bs[i]);
            compiled++;
        }
        double total_comp_ms = (double)(wall_ns() - t0) / 1e6;
        size_t rss1 = read_kb_field("/proc/self/status", "VmRSS:");
        size_t avail1 = read_kb_field("/proc/meminfo", "MemAvailable:");
        uint64_t te0 = wall_ns();
        for (int i = 0; i < compiled; i++) {
            Execution *e = NULL;
            if (p->Execution_create(cs[i], &e)) break;
            p->Execution_setInput(e, 0, NULL, io_in, a_sz);
            p->Execution_setOutput(e, 0, NULL, io_out, o_sz);
            int rc = (bs[i] && p->exec_burst_compute) ? p->exec_burst_compute(e, bs[i]) : p->Execution_compute(e);
            p->Execution_free(e);
            if (rc) break;
            executed++;
        }
        double total_exec_ms = (double)(wall_ns() - te0) / 1e6;
        size_t rss2 = read_kb_field("/proc/self/status", "VmRSS:");
        size_t avail2 = read_kb_field("/proc/meminfo", "MemAvailable:");
        line(r, "  compiled=%d/%d (%.1f ms) | executed=%d/%d (%.2f ms total, %.3f ms/layer)\n",
             compiled, n_layers, total_comp_ms, executed, compiled, total_exec_ms,
             executed ? total_exec_ms / executed : 0.0);
        line(r, "  VmRSS: %zu -> %zu -> %zu MB (delta %+ld MB) | MemAvail: %zu -> %zu -> %zu MB (delta %+ld MB)\n",
             rss0/1024, rss1/1024, rss2/1024, ((long)rss2 - (long)rss0)/1024,
             avail0/1024, avail1/1024, avail2/1024, ((long)avail2 - (long)avail0)/1024);
    } else {
        line(r, "  slab memfd/mem_create_from_fd unavailable (errno=%d)\n", errno);
    }
    for (int i = n_layers - 1; i >= 0; i--) {
        if (bs[i] && p->burst_free) p->burst_free(bs[i]);
        if (cs[i]) p->Compilation_free(cs[i]);
        if (ms[i]) p->Model_free(ms[i]);
    }
    if (slab_mem && p->mem_free) p->mem_free(slab_mem);
    if (slab_map) munmap(slab_map, slab_sz);
    if (slab_fd >= 0) close(slab_fd);
    free(io_in); free(io_out); free(w_s8); free(bias); free(scales);
}

static void probe_bilinear_accuracy_case(const Api *p, Report *r, const Device *d,
                                         const char *label, uint32_t M, uint32_t K, uint32_t N, bool silu_dist) {
    float *X = malloc((size_t)M * K * sizeof(float));
    float *W = malloc((size_t)N * K * sizeof(float));
    float *Y_ref = malloc((size_t)M * N * sizeof(float));
    float *amax_x = malloc((size_t)M * sizeof(float));
    float *amax_w = malloc((size_t)N * sizeof(float));
    float *w_scales = malloc((size_t)N * sizeof(float));
    uint8_t *x_u8 = malloc((size_t)M * K);
    int8_t  *w_s8 = malloc((size_t)N * K);
    int32_t *bias = calloc(N, sizeof(int32_t));
    uint8_t *y_u8 = malloc((size_t)M * N);
    if (!X || !W || !Y_ref || !amax_x || !amax_w || !w_scales || !x_u8 || !w_s8 || !bias || !y_u8) goto out;

    uint32_t rng = silu_dist ? 0x22334455u : 0x11223344u;
    for (uint32_t m = 0; m < M; m++) {
        for (uint32_t k = 0; k < K; k++) {
            float u = frand_sym(&rng) + frand_sym(&rng) + frand_sym(&rng);
            float v = u * 0.45f;
            if ((k % 64) == 7 || (m % 32) == 5) v *= 5.0f; /* outlier spikes */
            if (silu_dist) v = v / (1.0f + expf(-v));
            X[(size_t)m * K + k] = v;
        }
    }
    for (uint32_t n = 0; n < N; n++) {
        float row_scale = 0.02f * (0.25f + 2.0f * fabsf(frand_sym(&rng)));
        if ((n % 64) == 3) row_scale *= 8.0f; /* heavy channel scale difference */
        for (uint32_t k = 0; k < K; k++) {
            W[(size_t)n * K + k] = (frand_sym(&rng) + frand_sym(&rng)) * row_scale;
        }
    }

    /* Bilinear quantize X per row, W per output channel */
    for (uint32_t m = 0; m < M; m++) {
        float mx = 0.0f;
        for (uint32_t k = 0; k < K; k++) { float a = fabsf(X[(size_t)m * K + k]); if (a > mx) mx = a; }
        if (mx < 1e-12f) mx = 1e-12f;
        amax_x[m] = mx;
        float inv = 127.0f / mx;
        for (uint32_t k = 0; k < K; k++) {
            int q = 128 + (int)lrintf(X[(size_t)m * K + k] * inv);
            x_u8[(size_t)m * K + k] = (uint8_t)(q < 0 ? 0 : q > 255 ? 255 : q);
        }
    }
    for (uint32_t n = 0; n < N; n++) {
        float mx = 0.0f;
        for (uint32_t k = 0; k < K; k++) { float a = fabsf(W[(size_t)n * K + k]); if (a > mx) mx = a; }
        if (mx < 1e-12f) mx = 1e-12f;
        amax_w[n] = mx;
        w_scales[n] = mx / 127.0f;
        float inv = 127.0f / mx;
        for (uint32_t k = 0; k < K; k++) {
            int q = (int)lrintf(W[(size_t)n * K + k] * inv);
            w_s8[(size_t)n * K + k] = (int8_t)(q < -127 ? -127 : q > 127 ? 127 : q);
        }
    }

    /* Exact FP32 reference (subset or full — 256*1024*4096 is fast enough on host? Only 32 rows for speed) */
    uint32_t ref_M = 32;
    double norm_max_z = 0.0;
    for (uint32_t m = 0; m < ref_M; m++) {
        for (uint32_t n = 0; n < N; n++) {
            double acc = 0.0;
            const float *xr = X + (size_t)m * K;
            const float *wr = W + (size_t)n * K;
            for (uint32_t k = 0; k < K; k++) acc += (double)xr[k] * (double)wr[k];
            Y_ref[(size_t)m * N + n] = (float)acc;
            double z = fabs(acc) / ((double)amax_x[m] * (double)amax_w[n]);
            if (z > norm_max_z) norm_max_z = z;
        }
    }
    line(r, "  Case %-18s [%u,%u]x[%u,%u]: max|z_hat|=%.3f (ideal sqrt(K)*std)\n",
         label, M, K, N, K, norm_max_z);

    /* Sweep output scale S_y on normalized z_hat = (X_hat @ W_hat^T) */
    const float sy_cands[] = {0.015f, 0.03f, 0.05f, 0.10f, 0.20f, 0.40f};
    const Device *only[] = {d};
    const int32_t act = ANEURALNETWORKS_FUSED_NONE, pad = ANEURALNETWORKS_PADDING_VALID, st1 = 1;
    const Operand scalar_i32 = {ANEURALNETWORKS_INT32, 0, NULL, 0, 0};
    const uint32_t d_x4[] = {1, 1, M, K}, d_w4[] = {N, 1, 1, K}, d_y4[] = {1, 1, M, N}, d_b[] = {N};

    for (size_t si = 0; si < sizeof(sy_cands) / sizeof(sy_cands[0]); si++) {
        float sy = sy_cands[si];
        Model *m = NULL; Compilation *c = NULL; Execution *e = NULL;
        p->Model_create(&m);
        Operand ox = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM, 4, d_x4, 1.0f/127.0f, 128};
        Operand ow = {ANEURALNETWORKS_TENSOR_QUANT8_SYMM_PER_CHANNEL, 4, d_w4, 0.0f, 0};
        Operand ob = {ANEURALNETWORKS_TENSOR_INT32, 1, d_b, 0.0f, 0};
        Operand oy = {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM, 4, d_y4, sy, 128};
        p->Model_addOperand(m, &ox);
        p->Model_addOperand(m, &ow);
        /* For unit-normalized z_hat, pass w_hat scale = 1/127 (channel scaling factored out!) */
        float *unit_scales = malloc((size_t)N * sizeof(float));
        for (uint32_t n = 0; n < N; n++) unit_scales[n] = 1.0f / 127.0f;
        ANeuralNetworksSymmPerChannelQuantParams sp = {0, N, unit_scales};
        p->model_set_symm_per_ch(m, 1, &sp);
        p->Model_setOperandValue(m, 1, w_s8, (size_t)N * K);
        p->Model_addOperand(m, &ob);
        p->Model_setOperandValue(m, 2, bias, (size_t)N * sizeof(int32_t));
        p->Model_addOperand(m, &scalar_i32); p->Model_setOperandValue(m, 3, &pad, sizeof(pad));
        p->Model_addOperand(m, &scalar_i32); p->Model_setOperandValue(m, 4, &st1, sizeof(st1));
        p->Model_addOperand(m, &scalar_i32); p->Model_setOperandValue(m, 5, &st1, sizeof(st1));
        p->Model_addOperand(m, &scalar_i32); p->Model_setOperandValue(m, 6, &act, sizeof(act));
        p->Model_addOperand(m, &oy);
        uint32_t op_in[] = {0,1,2,3,4,5,6}, op_out[] = {7}, m_in[] = {0}, m_out[] = {7};
        p->Model_addOperation(m, ANEURALNETWORKS_CONV_2D, 7, op_in, 1, op_out);
        p->Model_identifyInputsAndOutputs(m, 1, m_in, 1, m_out);
        p->Model_finish(m);
        int rc = p->Compilation_createForDevices(m, only, 1, &c);
        if (!rc) rc = p->Compilation_finish(c);
        if (!rc) rc = p->Execution_create(c, &e);
        if (!rc) {
            p->Execution_setInput(e, 0, NULL, x_u8, (size_t)M * K);
            p->Execution_setOutput(e, 0, NULL, y_u8, (size_t)M * N);
            rc = p->Execution_compute(e);
        }
        if (!rc) {
            double dot = 0.0, na = 0.0, nb = 0.0, err2 = 0.0, max_ae = 0.0;
            size_t clips = 0;
            for (uint32_t row = 0; row < ref_M; row++) {
                float sx_row = amax_x[row] * sy;
                for (uint32_t n = 0; n < N; n++) {
                    uint8_t q = y_u8[(size_t)row * N + n];
                    if (q == 0 || q == 255) clips++;
                    double y_hat = (double)((int)q - 128) * (double)sx_row * (double)amax_w[n];
                    double y_r = (double)Y_ref[(size_t)row * N + n];
                    double dlt = y_hat - y_r;
                    dot += y_hat * y_r; na += y_hat * y_hat; nb += y_r * y_r;
                    err2 += dlt * dlt;
                    if (fabs(dlt) > max_ae) max_ae = fabs(dlt);
                }
            }
            double cos_sim = (na > 0 && nb > 0) ? dot / (sqrt(na) * sqrt(nb)) : 0.0;
            double rel_rmse = (nb > 0) ? sqrt(err2 / nb) : 0.0;
            line(r, "    S_y=%.3f (range +/-%.1f): cos=%.6f rel_rmse=%.4f clips=%zu/%u\n",
                 sy, sy * 127.0f, cos_sim, rel_rmse, clips, ref_M * N);
        } else {
            line(r, "    S_y=%.3f: err %d\n", sy, rc);
        }
        free(unit_scales);
        if (e) p->Execution_free(e);
        if (c) p->Compilation_free(c);
        if (m) p->Model_free(m);
    }
out:
    free(X); free(W); free(Y_ref); free(amax_x); free(amax_w); free(w_scales);
    free(x_u8); free(w_s8); free(bias); free(y_u8);
}

static void probe_edgetpu_asr_architecture(const Api *p, Report *r, const Device *d) {
    line(r, "\n  ===========================================================\n");
    line(r, "  === EDGETPU ASR ARCHITECTURE PROBE (Parakeet 0.6B Shapes) ===\n");
    line(r, "  ===========================================================\n");
    line(r, "  FL3-FL5 APIs: burst=%d reusable=%d cache=%d pref=%d memfd=%d setOpValMem=%d symmPerCh=%d\n",
         p->burst_create && p->exec_burst_compute ? 1 : 0,
         p->exec_set_reusable ? 1 : 0,
         p->comp_set_caching ? 1 : 0,
         p->comp_set_preference ? 1 : 0,
         p->mem_create_from_fd && p->exec_set_input_mem ? 1 : 0,
         p->model_set_op_val_mem ? 1 : 0,
         p->model_set_symm_per_ch ? 1 : 0);

    /* 1A. Transport & M_tile Sweep (CONV1x1 SYMM_PER_CH + ASharedMemory Burst) */
    line(r, "\n  --- 1A. Transport & M_tile Sweep (3w + 15t vs NEON 4t cpu4-7) ---\n");
    probe_edgetpu_transport_tile(p, r, d, 128, 1024, 4096, true);
    probe_edgetpu_transport_tile(p, r, d, 160, 1024, 4096, true);
    probe_edgetpu_transport_tile(p, r, d, 256, 1024, 4096, true);
    probe_edgetpu_transport_tile(p, r, d, 128, 4096, 1024, true);
    probe_edgetpu_transport_tile(p, r, d, 256, 4096, 1024, true);
    probe_edgetpu_transport_tile(p, r, d, 128, 1024, 2048, true);
    probe_edgetpu_transport_tile(p, r, d, 256, 1024, 2048, true);
    probe_edgetpu_transport_tile(p, r, d, 128, 1024, 1024, true);
    probe_edgetpu_transport_tile(p, r, d, 256, 1024, 1024, true);
    probe_edgetpu_transport_tile(p, r, d, 64,  1024, 4096, true);
    probe_edgetpu_transport_tile(p, r, d, 64,  4096, 1024, true);
    probe_edgetpu_transport_tile(p, r, d, 64,  1024, 1024, true);
    /* Whisper Large-v3-Turbo shapes (d_model=1280, d_ff=5120) */
    probe_edgetpu_transport_tile(p, r, d, 128, 1280, 5120, true);
    probe_edgetpu_transport_tile(p, r, d, 128, 5120, 1280, true);

    /* 1B. Kernel & Output Precision Matrix */
    line(r, "\n  --- 1B. Kernel & Precision Matrix (Dynamic W / Per-Ch / FP32 / INT16 / INT32) ---\n");
    const int32_t act = ANEURALNETWORKS_FUSED_NONE, pad = ANEURALNETWORKS_PADDING_VALID, st1 = 1;
    const bool b_false = false, b_true = true;
    const Operand si32 = {ANEURALNETWORKS_INT32, 0, NULL, 0, 0};
    const Operand sbool = {ANEURALNETWORKS_BOOL, 0, NULL, 0, 0};
    const uint32_t d_x2[]={64,128}, d_w2[]={128,128}, d_b[]={128}, d_y2[]={64,128};
    const uint32_t d_x3[]={1,64,128}, d_w3[]={1,128,128}, d_y3[]={1,64,128};
    const uint32_t d_x4[]={1,1,64,128}, d_w4[]={128,1,1,128}, d_y4[]={1,1,64,128};
    uint8_t *w_u8 = calloc(128*128, 1); int8_t *w_s8 = calloc(128*128, 1);
    int32_t *bias = calloc(128, sizeof(int32_t)); float *scales = malloc(128*sizeof(float));
    if (w_u8 && w_s8 && bias && scales) {
        memset(w_u8, 128, 128*128);
        for (int i=0;i<128;i++) scales[i]=0.02f;
        /* Dynamic W FC */
        {
            const Operand ops[] = {
                {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_x2,0.02f,128},
                {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_w2,0.02f,128},
                {ANEURALNETWORKS_TENSOR_INT32,1,d_b,0.0004f,0}, si32,
                {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_y2,0.1f,128},
            };
            const void *vals[] = {NULL,NULL,bias,&act,NULL};
            const size_t vsz[] = {0,0,128*sizeof(int32_t),sizeof(act),0};
            const uint32_t ins[]={0,1}, opi[]={0,1,2,3}, out[]={4};
            check_compile_variant(p,r,d,"FC Dynamic W (QUANT8_ASYMM)",ANEURALNETWORKS_FULLY_CONNECTED,5,ops,vals,vsz,-1,NULL,2,ins,4,opi,1,out);
        }
        /* Dynamic BATCH_MATMUL QUANT8_ASYMM_SIGNED */
        {
            const Operand ops[] = {
                {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM_SIGNED,3,d_x3,0.02f,0},
                {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM_SIGNED,3,d_w3,0.02f,0},
                sbool, sbool,
                {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM_SIGNED,3,d_y3,0.1f,0},
            };
            const void *vals[] = {NULL,NULL,&b_false,&b_true,NULL};
            const size_t vsz[] = {0,0,sizeof(b_false),sizeof(b_true),0};
            const uint32_t ins[]={0,1}, opi[]={0,1,2,3}, out[]={4};
            check_compile_variant(p,r,d,"BATCH_MATMUL Dynamic W (ASYMM_S8)",ANEURALNETWORKS_BATCH_MATMUL,5,ops,vals,vsz,-1,NULL,2,ins,4,opi,1,out);
        }
        /* Constant FC QUANT8_ASYMM_SIGNED */
        {
            const Operand ops[] = {
                {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM_SIGNED,2,d_x2,0.02f,0},
                {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM_SIGNED,2,d_w2,0.02f,0},
                {ANEURALNETWORKS_TENSOR_INT32,1,d_b,0.0004f,0}, si32,
                {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM_SIGNED,2,d_y2,0.1f,0},
            };
            const void *vals[] = {NULL,w_s8,bias,&act,NULL};
            const size_t vsz[] = {0,128*128,128*sizeof(int32_t),sizeof(act),0};
            const uint32_t ins[]={0}, opi[]={0,1,2,3}, out[]={4};
            check_compile_variant(p,r,d,"FC Const W (QUANT8_ASYMM_SIGNED)",ANEURALNETWORKS_FULLY_CONNECTED,5,ops,vals,vsz,-1,NULL,1,ins,4,opi,1,out);
        }
        /* Constant 1x1 CONV_2D SYMM_PER_CHANNEL (ASYMM U8) */
        {
            const Operand ops[] = {
                {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,4,d_x4,0.02f,128},
                {ANEURALNETWORKS_TENSOR_QUANT8_SYMM_PER_CHANNEL,4,d_w4,0.0f,0},
                {ANEURALNETWORKS_TENSOR_INT32,1,d_b,0.0f,0}, si32, si32, si32, si32,
                {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,4,d_y4,0.1f,128},
            };
            ANeuralNetworksSymmPerChannelQuantParams sp = {0, 128, scales};
            const void *vals[] = {NULL,w_s8,bias,&pad,&st1,&st1,&act,NULL};
            const size_t vsz[] = {0,128*128,128*sizeof(int32_t),sizeof(pad),sizeof(st1),sizeof(st1),sizeof(act),0};
            const uint32_t ins[]={0}, opi[]={0,1,2,3,4,5,6}, out[]={7};
            check_compile_variant(p,r,d,"CONV1x1 SYMM_PER_CH (ASYMM_U8)",ANEURALNETWORKS_CONV_2D,8,ops,vals,vsz,1,&sp,1,ins,7,opi,1,out);
        }
        /* Constant 1x1 CONV_2D SYMM_PER_CHANNEL (ASYMM_SIGNED S8) */
        {
            const Operand ops[] = {
                {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM_SIGNED,4,d_x4,0.02f,0},
                {ANEURALNETWORKS_TENSOR_QUANT8_SYMM_PER_CHANNEL,4,d_w4,0.0f,0},
                {ANEURALNETWORKS_TENSOR_INT32,1,d_b,0.0f,0}, si32, si32, si32, si32,
                {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM_SIGNED,4,d_y4,0.1f,0},
            };
            ANeuralNetworksSymmPerChannelQuantParams sp = {0, 128, scales};
            const void *vals[] = {NULL,w_s8,bias,&pad,&st1,&st1,&act,NULL};
            const size_t vsz[] = {0,128*128,128*sizeof(int32_t),sizeof(pad),sizeof(st1),sizeof(st1),sizeof(act),0};
            const uint32_t ins[]={0}, opi[]={0,1,2,3,4,5,6}, out[]={7};
            check_compile_variant(p,r,d,"CONV1x1 SYMM_PER_CH (ASYMM_S8)",ANEURALNETWORKS_CONV_2D,8,ops,vals,vsz,1,&sp,1,ins,7,opi,1,out);
        }
        /* Higher precision output probes */
        {
            const Operand ops[] = {
                {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_x2,0.02f,128},
                {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_w2,0.02f,128},
                {ANEURALNETWORKS_TENSOR_INT32,1,d_b,0.0004f,0}, si32,
                {ANEURALNETWORKS_TENSOR_QUANT16_ASYMM,2,d_y2,0.001f,32768},
            };
            const void *vals[] = {NULL,w_u8,bias,&act,NULL};
            const size_t vsz[] = {0,128*128,128*sizeof(int32_t),sizeof(act),0};
            const uint32_t ins[]={0}, opi[]={0,1,2,3}, out[]={4};
            check_compile_variant(p,r,d,"FC QUANT8->QUANT16_ASYMM out",ANEURALNETWORKS_FULLY_CONNECTED,5,ops,vals,vsz,-1,NULL,1,ins,4,opi,1,out);
        }
        {
            const Operand ops[] = {
                {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_x2,0.02f,128},
                {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,d_w2,0.02f,128},
                {ANEURALNETWORKS_TENSOR_INT32,1,d_b,0.0004f,0}, si32,
                {ANEURALNETWORKS_TENSOR_INT32,2,d_y2,0.0004f,0},
            };
            const void *vals[] = {NULL,w_u8,bias,&act,NULL};
            const size_t vsz[] = {0,128*128,128*sizeof(int32_t),sizeof(act),0};
            const uint32_t ins[]={0}, opi[]={0,1,2,3}, out[]={4};
            check_compile_variant(p,r,d,"FC QUANT8->INT32 out",ANEURALNETWORKS_FULLY_CONNECTED,5,ops,vals,vsz,-1,NULL,1,ins,4,opi,1,out);
        }
        /* Chains */
        check_chain_variant(p, r, d, "CHAIN FC -> DEQUANT(FP32)", false, false, true);
        check_chain_variant(p, r, d, "CHAIN CONV1x1(PER_CH) -> DEQUANT(FP32)", false, true, true);
        check_chain_variant(p, r, d, "CHAIN QUANT(FP32) -> FC -> DEQUANT", true, false, true);
        check_chain_variant(p, r, d, "CHAIN QUANT(FP32) -> CONV1x1 -> DEQUANT", true, true, true);
    }
    free(w_u8); free(w_s8); free(bias); free(scales);

    /* 1C & 1D. Caching + Capacity + RAM */
    probe_caching_and_capacity(p, r, d);

    /* 1E skipped in ashmem rerun? Keep only fast 1C+1D; also probe Dynamic-W FC throughput! */
    line(r, "\n  --- 1F. Dynamic-W FC [128,1024]x[4096,1024] Throughput ---\n");
    {
        const uint32_t M = 128, K = 1024, N = 4096;
        const size_t a_sz = (size_t)M*K, w_sz = (size_t)N*K, o_sz = (size_t)M*N;
        uint8_t *a = calloc(a_sz, 1), *w = calloc(w_sz, 1), *o = calloc(o_sz, 1);
        int32_t *bias = calloc(N, sizeof(int32_t));
        const Device *only[] = {d};
        Model *m = NULL; Compilation *c = NULL; Burst *b = NULL;
        const int32_t act = ANEURALNETWORKS_FUSED_NONE;
        const Operand si32 = {ANEURALNETWORKS_INT32, 0, NULL, 0, 0};
        const uint32_t dx[]={M,K}, dw[]={N,K}, db[]={N}, dy[]={M,N};
        const Operand ops[] = {
            {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,dx,1.0f/127.0f,128},
            {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,dw,1.0f/127.0f,128},
            {ANEURALNETWORKS_TENSOR_INT32,1,db,1.0f/(127.0f*127.0f),0}, si32,
            {ANEURALNETWORKS_TENSOR_QUANT8_ASYMM,2,dy,0.2f,128},
        };
        if (a && w && o && bias && !p->Model_create(&m)) {
            memset(a, 130, a_sz); memset(w, 129, w_sz);
            for (int i=0;i<5;i++) p->Model_addOperand(m, &ops[i]);
            p->Model_setOperandValue(m, 2, bias, (size_t)N*sizeof(int32_t));
            p->Model_setOperandValue(m, 3, &act, sizeof(act));
            uint32_t opi[]={0,1,2,3}, opo[]={4}, mi[]={0,1}, mo[]={4};
            p->Model_addOperation(m, ANEURALNETWORKS_FULLY_CONNECTED, 4, opi, 1, opo);
            p->Model_identifyInputsAndOutputs(m, 2, mi, 1, mo);
            p->Model_finish(m);
            uint64_t t0 = wall_ns();
            int rc = p->Compilation_createForDevices(m, only, 1, &c);
            if (!rc && p->comp_set_preference) p->comp_set_preference(c, ANEURALNETWORKS_PREFER_SUSTAINED_SPEED);
            if (!rc) rc = p->Compilation_finish(c);
            double comp_ms = (double)(wall_ns()-t0)/1e6;
            if (!rc) {
                void *am=NULL, *wm=NULL, *om=NULL;
                int afd=probe_memfd_create("dyn_a",a_sz,&am), wfd=probe_memfd_create("dyn_w",w_sz,&wm), ofd=probe_memfd_create("dyn_o",o_sz,&om);
                long ps = sysconf(_SC_PAGESIZE); if (ps<=0) ps=4096;
                size_t aa=(a_sz+ps-1)&~(ps-1), wa=(w_sz+ps-1)&~(ps-1), oa=(o_sz+ps-1)&~(ps-1);
                Memory *amm=NULL,*wmm=NULL,*omm=NULL;
                if (afd>=0 && wfd>=0 && ofd>=0 &&
                    !p->mem_create_from_fd(aa,PROT_READ|PROT_WRITE,afd,0,&amm) &&
                    !p->mem_create_from_fd(wa,PROT_READ|PROT_WRITE,wfd,0,&wmm) &&
                    !p->mem_create_from_fd(oa,PROT_READ|PROT_WRITE,ofd,0,&omm) &&
                    !p->burst_create(c,&b)) {
                    memcpy(am,a,a_sz); memcpy(wm,w,w_sz);
                    double sum=0; int ok=1;
                    for (int it=0;it<13;it++){
                        Execution *e=NULL;
                        if (p->Execution_create(c,&e) ||
                            p->exec_set_input_mem(e,0,NULL,amm,0,a_sz) ||
                            p->exec_set_input_mem(e,1,NULL,wmm,0,w_sz) ||
                            p->exec_set_output_mem(e,0,NULL,omm,0,o_sz)) { if(e)p->Execution_free(e); ok=0; break; }
                        uint64_t s0=wall_ns();
                        rc = p->exec_burst_compute(e,b);
                        uint64_t s1=wall_ns();
                        p->Execution_free(e);
                        if (rc) { ok=0; break; }
                        if (it>=3) sum+=(double)(s1-s0)/1e6;
                    }
                    line(r, "  DynW FC [128,1024]x[4096,1024]: comp=%.1fms burst=%s%.3fms (%.0f GOPS)\n",
                         comp_ms, ok?"":"ERR ", ok?sum/10.0:(double)rc, ok?(2.0*M*K*N/1e9)/(sum/10.0/1e3):0.0);
                } else line(r, "  DynW FC: ashmem/burst setup failed (rc=%d)\n", rc);
                if (b) p->burst_free(b);
                if (amm) p->mem_free(amm); if (wmm) p->mem_free(wmm); if (omm) p->mem_free(omm);
                if (am) munmap(am,aa); if (wm) munmap(wm,wa); if (om) munmap(om,oa);
                if (afd>=0) close(afd); if (wfd>=0) close(wfd); if (ofd>=0) close(ofd);
            } else line(r, "  DynW FC compile err %d\n", rc);
        }
        if (c) p->Compilation_free(c); if (m) p->Model_free(m);
        free(a); free(w); free(o); free(bias);
    }

    /* 1E. Bilinear Normalization Accuracy Test */
    line(r, "\n  --- 1E. Bilinear Row+Channel Normalized FP32 Accuracy ---\n");
    probe_bilinear_accuracy_case(p, r, d, "LN+Outlier(FF1)", 256, 1024, 4096, false);
    probe_bilinear_accuracy_case(p, r, d, "SiLU+Outlier(FF2)", 256, 4096, 1024, true);
}
#endif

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
    OPTIONAL(burst_create,"ANeuralNetworksBurst_create");
    OPTIONAL(burst_free,"ANeuralNetworksBurst_free");
    OPTIONAL(exec_burst_compute,"ANeuralNetworksExecution_burstCompute");
    OPTIONAL(exec_set_reusable,"ANeuralNetworksExecution_setReusable");
    OPTIONAL(comp_set_caching,"ANeuralNetworksCompilation_setCaching");
    OPTIONAL(comp_set_preference,"ANeuralNetworksCompilation_setPreference");
    OPTIONAL(mem_create_from_fd,"ANeuralNetworksMemory_createFromFd");
    OPTIONAL(mem_free,"ANeuralNetworksMemory_free");
    OPTIONAL(exec_set_input_mem,"ANeuralNetworksExecution_setInputFromMemory");
    OPTIONAL(exec_set_output_mem,"ANeuralNetworksExecution_setOutputFromMemory");
    OPTIONAL(model_set_op_val_mem,"ANeuralNetworksModel_setOperandValueFromMemory");
    OPTIONAL(model_set_symm_per_ch,"ANeuralNetworksModel_setOperandSymmPerChannelQuantParams");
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
#if defined(__ANDROID__) && defined(__aarch64__)
        if (type==4) {
            probe_tpu_op_matrix(&api,&r,d);
            probe_whisper_ffn_gate(&api,&r,d);
            if (name && strstr(name, "edgetpu") != NULL) {
                probe_edgetpu_asr_architecture(&api,&r,d);
            }
        }
#endif
    }
    line(&r,"\nAccelerator-class devices passing at least one exclusive test: %u\n",pass_accel);
    line(&r,"A PASS tests only that graph through the named driver, not Whisper support or physical TPU utilization.\n");
    status = 0;
done:
#ifndef __ANDROID__
    dlclose(lib);
#else
    /* libneuralnetworks.so spawns internal Binder/NNAPI worker threads using static state;
     * unmapping it via dlclose() causes SIGSEGV (SEGV_MAPERR) in live worker threads. */
    (void)lib;
#endif
    return status;
}

#ifdef PROBE_JNI
#include <jni.h>
#include "vulkan_probe.inc"
JNIEXPORT jstring JNICALL Java_org_swordintel_pixelprobe_MainActivity_runProbe(JNIEnv *env, jclass cls) {
    (void)cls;
    char report[65536]={0};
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
