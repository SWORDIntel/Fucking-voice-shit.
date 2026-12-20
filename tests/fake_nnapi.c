/* A host test fixture only. Not an implementation of NNAPI. */
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
typedef struct { int32_t type; uint32_t n; const uint32_t *dims; float scale; int32_t zp; } Operand;
typedef struct { int code, type; void *out; size_t size; } State;
static int device;
int ANeuralNetworks_getDeviceCount(uint32_t *n){*n=1;return 0;}
int ANeuralNetworks_getDevice(uint32_t i, void **out){if(i)return 4;*out=&device;return 0;}
int ANeuralNetworksDevice_getName(const void *d,const char **s){(void)d;*s="fixture-accelerator";return 0;}
int ANeuralNetworksDevice_getType(const void *d,int32_t *t){(void)d;*t=4;return 0;}
int ANeuralNetworksDevice_getFeatureLevel(const void *d,int64_t *t){(void)d;*t=5;return 0;}
int ANeuralNetworksModel_create(State **s){*s=calloc(1,sizeof **s);return *s?0:1;}
void ANeuralNetworksModel_free(State *s){free(s);}
int ANeuralNetworksModel_addOperand(State *s,const Operand *t){if(!s->type)s->type=t->type;return 0;}
int ANeuralNetworksModel_setOperandValue(State *s,int32_t i,const void *v,size_t n){(void)s;(void)i;(void)v;(void)n;return 0;}
int ANeuralNetworksModel_addOperation(State *s,int32_t c,uint32_t n,const uint32_t *in,uint32_t m,const uint32_t *out){(void)n;(void)in;(void)m;(void)out;s->code=c;return 0;}
int ANeuralNetworksModel_identifyInputsAndOutputs(State *s,uint32_t n,const uint32_t *in,uint32_t m,const uint32_t *out){(void)s;(void)n;(void)in;(void)m;(void)out;return 0;}
int ANeuralNetworksModel_finish(State *s){(void)s;return 0;}
int ANeuralNetworksModel_getSupportedOperationsForDevices(const State *s,const void *const *d,uint32_t n,bool *ok){(void)s;*ok=n==1&&d[0]==&device;return 0;}
int ANeuralNetworksCompilation_createForDevices(State *s,const void *const *d,uint32_t n,State **out){if(n!=1||d[0]!=&device)return 4;*out=s;return 0;}
int ANeuralNetworksCompilation_finish(State *s){(void)s;return 0;}
void ANeuralNetworksCompilation_free(State *s){(void)s;}
int ANeuralNetworksExecution_create(State *s,State **out){*out=s;return 0;}
void ANeuralNetworksExecution_free(State *s){(void)s;}
int ANeuralNetworksExecution_setInput(State *s,int32_t i,const Operand *t,const void *v,size_t n){(void)s;(void)i;(void)t;(void)v;(void)n;return 0;}
int ANeuralNetworksExecution_setOutput(State *s,int32_t i,const Operand *t,void *v,size_t n){(void)i;(void)t;s->out=v;s->size=n;return 0;}
int ANeuralNetworksExecution_compute(State *s){
    const uint8_t q[]={134,138,142,146};
    const float f[]={3,5,7,9}, fc[]={31,19};
    const void *data=s->code==9?(const void*)fc:s->type==5?(const void*)q:(const void*)f;
    size_t len=s->code==9?sizeof fc:s->type==5?sizeof q:sizeof f;
    if(s->size!=len||!s->out)return 4;
    memcpy(s->out,data,len);return 0;
}
int ANeuralNetworksExecution_setMeasureTiming(State *s,bool enabled){(void)s;return enabled?0:4;}
int ANeuralNetworksExecution_getDuration(const State *s,int32_t code,uint64_t *out){(void)s;*out=code==0?123:456;return 0;}
