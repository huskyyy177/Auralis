/* Auralis, 2026-12-28. GNU Library General Public License v2 or later.
 * This module is private to the numerical library. The exported streaming
 * entry points serialize access to the shared class and FFT tables. */
#include "port.h"
#include <stdarg.h>

static void noop(GObject *obj) {(void)obj;}
GObjectClass base_object={NULL,NULL,noop};
static GType models[6];
static int registered;
static void release_types(void) {
    while(registered) {
        GType cls=models[--registered];
        if(cls->info->base_finalize)cls->info->base_finalize(cls);
        free(cls);
    }
}
GType g_type_register_static(GType parent,const char *name,const GTypeInfo *info,int flags) {
    GType cls=(GType)calloc(1,info->class_size);
    assert(registered<6);
    if(!registered)atexit(release_types);
    models[registered++]=cls;
    if(parent->info)memcpy(cls,parent,parent->info->class_size);
    memset(cls->properties,0,sizeof cls->properties);
    cls->parent_type=parent;
    cls->info=info;
    if(info->base_init)info->base_init(cls);
    info->class_init(cls,NULL);
    return cls;
}
void g_object_set(void *instance,const char *name,...) {
    GObject *obj=(GObject*)instance;
    for(GType cls=obj->cls;cls;cls=cls->parent_type) {
        for(int i=1;i<3;i++) {
            GParamSpec *prop=&cls->properties[i];
            if(!prop->name || strcmp(prop->name,name))continue;
            GValue v;
            va_list ap;
            va_start(ap,name);
            if(!strcmp(name,"band-centers"))v.p=va_arg(ap,GArray*);
            else if(!strcmp(name,"number-of-bands"))v.i=va_arg(ap,guint);
            else v.d=va_arg(ap,double);
            va_end(ap);
            cls->set_property(obj,i,&v,prop);
            return;
        }
    }
    assert(0);
}
static void construct(GType cls,GObject *obj) {
    if(cls->parent_type->info)construct(cls->parent_type,obj);
    cls->info->init(obj,obj->cls);
}
void *g_object_new(GType cls,void *unused) {
    GObject *obj=(GObject*)calloc(1,cls->info->instance_size);
    obj->cls=cls;
    obj->refs=1;
    construct(cls,obj);
    if(cls->parent_type->info) {
        g_object_set(obj,"playback-level",92.,NULL);
        if(cls->properties[1].name)g_object_set(obj,"number-of-bands",109u,NULL);
    }
    return obj;
}
void g_object_ref(void *instance) {++((GObject*)instance)->refs;}
void g_object_unref(void *instance) {
    GObject *obj=(GObject*)instance;
    if(obj && !--obj->refs) {
        obj->cls->finalize(obj);
        free(obj);
    }
}

/* Real, unnormalized FFT and inverse FFT. The ear model only requests
 * 256, 512 and 2048 points. Precompute bit reversal and twiddle factors. */
typedef GstFFTF64Complex Complex;
struct GstFFTF64 {
    int length;
    unsigned order[2048];
    Complex twiddle[1024],tmp[2048];
};
GstFFTF64 *gst_fft_f64_new(int n,int inverse) {
    assert(n>=2 && n<=2048 && !(n&(n-1)));
    GstFFTF64 *p=g_new0(GstFFTF64,1);
    p->length=n;
    for(int i=0;i<n;++i) {
        int value=i;
        for(int k=n;k>1;k>>=1) {
            p->order[i]=(p->order[i]<<1)|(value&1);
            value>>=1;
        }
    }
    for(int i=0;i<n/2;++i) {
        double phi=(inverse?2.:-2.)*M_PI*i/n;
        p->twiddle[i].r=cos(phi);
        p->twiddle[i].i=sin(phi);
    }
    return p;
}
void gst_fft_f64_free(GstFFTF64 *plan) {free(plan);}
static void transform(GstFFTF64 *p) {
    const int n=p->length;
    for(int len=2;len<=n;len*=2) {
        for(int start=0;start<n;start+=len) {
            for(int j=0;j<len/2;++j) {
                Complex *low=p->tmp+start+j,*high=low+len/2;
                Complex w=p->twiddle[j*(n/len)];
                double r=high->r*w.r-high->i*w.i;
                double i=high->r*w.i+high->i*w.r;
                high->r=low->r-r;high->i=low->i-i;
                low->r+=r;low->i+=i;
            }
        }
    }
}
void gst_fft_f64_fft(GstFFTF64 *p,const double *pcm,Complex *bins) {
    for(int j=0;j<p->length;++j) {
        p->tmp[p->order[j]].r=pcm[j];
        p->tmp[p->order[j]].i=0;
    }
    transform(p);
    memcpy(bins,p->tmp,sizeof(Complex)*(1+p->length/2));
}
void gst_fft_f64_inverse_fft(GstFFTF64 *p,const Complex *bins,double *pcm) {
    int n=p->length;
    for(int j=0;j<=n/2;++j)p->tmp[p->order[j]]=bins[j];
    for(int j=n/2+1;j<n;++j) {
        p->tmp[p->order[j]].r=bins[n-j].r;
        p->tmp[p->order[j]].i=-bins[n-j].i;
    }
    transform(p);
    for(int j=0;j<n;++j)pcm[j]=p->tmp[j].r;
}
