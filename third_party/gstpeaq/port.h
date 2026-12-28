/* Auralis, 2026-12-28. GNU Library General Public License v2 or later.
 * Small private adapter for the six fixed classes used by the GstPEAQ
 * model. No GStreamer or GLib runtime is loaded. See PORT.md. */
#pragma once
#include <stdlib.h>
#include <stddef.h>
#include <stdint.h>
#include <assert.h>
#include <limits.h>
#include <malloc.h>
#include <string.h>
#include <math.h>
#define g_assert(x) assert(x)
#define TRUE 1
#define FALSE 0
#define G_MAXUINT UINT_MAX
#define ABS(x) ((x)<0?-(x):(x))
#define MAX(a,b) ((a)>(b)?(a):(b))
#define MIN(a,b) ((a)<(b)?(a):(b))
typedef double gdouble;
typedef float gfloat;
typedef unsigned int guint;
typedef int gint;
typedef int gboolean;
typedef void *gpointer;
#define g_new(T,n) ((T*)malloc(sizeof(T)*(n)))
#define g_new0(T,n) ((T*)calloc((n),sizeof(T)))
#define g_newa(T,n) ((T*)_alloca(sizeof(T)*(n)))
#define g_free free
#define g_renew(T,p,n) ((T*)realloc((p),sizeof(T)*(n)))
/* Only the fixed double center-frequency vectors use GArray. */
typedef struct { guint len; double data[109]; } GArray;
#define g_array_sized_new(z,c,w,n) g_new0(GArray,1)
#define g_array_append_val(a,v) do {assert((a)->len<109); (a)->data[(a)->len++]=(v);} while(0)
#define g_array_unref free

typedef struct GObjectClass GObjectClass;
typedef GObjectClass *GType;
typedef struct { GType cls; unsigned refs; } GObject;
typedef GObject GTypeInstance;
typedef union { double d; guint i; void *p; } GValue;
typedef struct { const char *name; guint index; } GParamSpec;
typedef struct {
    size_t class_size;
    void (*base_init)(void*);
    void (*base_finalize)(void*);
    void (*class_init)(void*,void*);
    void *class_finalize;
    void *class_data;
    size_t instance_size,preallocs;
    void (*init)(GTypeInstance*,void*);
} GTypeInfo;
struct GObjectClass {
    GType parent_type;
    const GTypeInfo *info;
    void (*finalize)(GObject*);
    void (*set_property)(GObject*,guint,const GValue*,GParamSpec*);
    void (*get_property)(GObject*,guint,GValue*,GParamSpec*);
    GParamSpec properties[3];
};
extern GObjectClass base_object;
#define G_TYPE_OBJECT (&base_object)
#define G_OBJECT_CLASS(cls) ((GObjectClass*)(cls))
#define G_TYPE_CHECK_CLASS_CAST(klass,key,T) ((T*)(klass))
#define G_TYPE_CHECK_INSTANCE_CAST(obj,key,T) ((T*)(obj))
#define G_TYPE_INSTANCE_GET_CLASS(obj,key,T) ((T*)(((GObject*)(obj))->cls))
#define G_TYPE_CHECK_INSTANCE_TYPE(obj,key) (((GObject*)(obj))->cls==(key))
#define G_TYPE_CHECK_CLASS_TYPE(cls,key) ((cls)==(key))
#define G_OBJECT_WARN_INVALID_PROPERTY_ID(obj,id,pspec) assert(0)
#define g_type_class_peek(key) (key)
#define g_type_class_peek_parent(cls) (((GType)(cls))->parent_type)
#define g_value_get_pointer(v) ((v)->p)
#define g_value_get_uint(v) ((v)->i)
#define g_value_get_double(v) ((v)->d)
#define g_value_set_uint(v,x) ((v)->i=(x))
#define g_value_set_double(v,x) ((v)->d=(x))
#define g_param_spec_double(name,...) (name)
#define g_param_spec_pointer(name,...) (name)
#define g_param_spec_uint(name,...) (name)
#define g_object_class_install_property(cls,id,key) do { (cls)->properties[id].name=key;(cls)->properties[id].index=id; } while(0)
GType g_type_register_static(GType parent,const char *name,const GTypeInfo *info,int flags);
void *g_object_new(GType cls,void *unused);
void g_object_set(void *instance,const char *name,...);
void g_object_ref(void *instance);
void g_object_unref(void *instance);

typedef struct { double r,i; } GstFFTF64Complex;
typedef struct GstFFTF64 GstFFTF64;
GstFFTF64 *gst_fft_f64_new(int length,int inverse);
void gst_fft_f64_free(GstFFTF64 *plan);
void gst_fft_f64_fft(GstFFTF64 *plan,const double *pcm,GstFFTF64Complex *bins);
void gst_fft_f64_inverse_fft(GstFFTF64 *plan,const GstFFTF64Complex *bins,double *pcm);
