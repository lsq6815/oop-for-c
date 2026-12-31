#ifndef OOP_OOP_H
#define OOP_OOP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Basic object handle types. Every handle is the same pointer type. */
typedef struct oop_object *id;
typedef id Class;
typedef id SEL;
typedef id Method;
typedef id Property;
typedef id (*IMP)(id self, Method _cmd, const id *args, size_t argc);

#define nil ((id)0)

/* Ownership flags for methods. */
#define OOP_OWNERSHIP_AUTO      (-1)
#define OOP_RETURNS_NOT_OWNED   0
#define OOP_RETURNS_OWNED       1

/* Property attributes. Exactly one bit must be set. */
enum {
    OOP_PROP_STRONG = 1u << 0,
    OOP_PROP_WEAK   = 1u << 1,
    OOP_PROP_COPY   = 1u << 2,
    OOP_PROP_ASSIGN = 1u << 3
};

/* Built-in class objects. */
extern Class Object, ObjectMeta, Value, Number, Pointer, Null, String, Array,
             Dictionary, AutoreleasePool, SelectorClass, MethodClass, PropertyClass;

/* Startup */
void oop_runtime_init(void);

/* Queries */
Class object_getClass(id obj);
const char *class_getName(Class cls);
Class class_getSuperclass(Class cls);
Class class_getMetaclass(Class cls);
size_t class_getInstanceSize(Class cls);
int class_isFinalized(Class cls);

/* Class creation */
Class class_create(const char *name, Class superclass);
void class_finalize(Class cls);

/* Selectors */
SEL sel_registerName(const char *name);
const char *sel_getName(SEL sel);
size_t sel_getArity(SEL sel);
#define sel(name) sel_registerName(name)

/* Methods */
Method class_getMethod(Class cls, SEL name);
IMP class_getMethodImplementation(Class cls, SEL name);
void class_addMethod(Class cls, SEL name, IMP imp, int returns_owned);
void class_addClassMethod(Class cls, SEL name, IMP imp, int returns_owned);
void class_replaceMethod(Class cls, SEL name, IMP imp, int returns_owned);
SEL method_getName(Method m);
IMP method_getImplementation(Method m);
Class method_getOwner(Method m);
int method_returnsOwned(Method m);

/* Properties (fields) */
Property class_addProperty(Class cls, const char *name, unsigned attrs);
Property class_getProperty(Class cls, const char *name);
const char *property_getName(Property p);
unsigned property_getAttributes(Property p);
size_t property_getOffset(Property p);
Method property_getGetter(Property p);
Method property_getSetter(Property p);

/* Dispatch */
id send(id receiver, SEL name, ...);
id sendSuper(id receiver, Method _cmd, SEL name, ...);

/* Number boxing / unboxing */
id box_bool(bool v);
id box_short(short v);
id box_ushort(unsigned short v);
id box_int(int v);
id box_uint(unsigned int v);
id box_long(long v);
id box_ulong(unsigned long v);
id box_llong(long long v);
id box_ullong(unsigned long long v);
id box_float(float v);
id box_double(double v);

bool unbox_bool(id n);
short unbox_short(id n);
unsigned short unbox_ushort(id n);
int unbox_int(id n);
unsigned int unbox_uint(id n);
long unbox_long(id n);
unsigned long unbox_ulong(id n);
long long unbox_llong(id n);
unsigned long long unbox_ullong(id n);
float unbox_float(id n);
double unbox_double(id n);

/* Pointer boxing / unboxing */
id box_ptr(void *p);
void *unbox_ptr(id p);

/* Other value class entry points */
id string_from_cstr(const char *s);
id string_from_bytes(const char *bytes, size_t len);
const char *string_cstr(id s);
id null_object(void);

#endif
