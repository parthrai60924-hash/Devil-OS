#ifndef DEVIL_AML_H
#define DEVIL_AML_H
#include <stdint.h>
#include <stddef.h>
/* Bounded scoped namespace interpreter. No hardware/OperationRegion access. */
enum { AML_MAX_OBJECTS=64, AML_MAX_PACKAGE=8, AML_MAX_DEPTH=8 };
typedef struct { unsigned count, is_package; uint64_t item[AML_MAX_PACKAGE]; } aml_value;
typedef struct { unsigned depth;uint32_t seg[AML_MAX_DEPTH]; } aml_path;
typedef struct { aml_path path; uint8_t method,argc; aml_value value; const uint8_t *body; size_t length; } aml_object;
typedef struct { unsigned count; aml_object objects[AML_MAX_OBJECTS]; } aml_namespace;
int aml_load(aml_namespace *,const uint8_t *,size_t);
int aml_eval(const aml_namespace *,const char name[4],const uint64_t *,unsigned,aml_value *);
/* segments is count consecutive 4-byte NameSegs (no dots). */
int aml_eval_path(const aml_namespace *,const char *,unsigned,const uint64_t *,unsigned,aml_value *);
int aml_sleep_types(const aml_namespace *,unsigned,unsigned *,unsigned *);
#endif
