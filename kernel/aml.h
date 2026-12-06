#ifndef DEVIL_AML_H
#define DEVIL_AML_H
#include <stdint.h>
#include <stddef.h>
/* Bounded scoped namespace interpreter. Restricted byte-oriented region access through explicit caller policy. */
enum { AML_MAX_OBJECTS=64, AML_MAX_PACKAGE=24, AML_MAX_DEPTH=8, AML_MAX_STRING=64, AML_MAX_BUFFER=256 };
/* Register ResourceTemplate values use reg_mask and metadata bytes; item stores address. */
typedef struct { unsigned count,is_package,reg_mask,is_string,string_length,is_buffer,buffer_length; uint64_t item[AML_MAX_PACKAGE]; uint32_t reg_meta[AML_MAX_PACKAGE]; char string[AML_MAX_STRING]; uint8_t buffer[AML_MAX_BUFFER]; } aml_value;
typedef struct { unsigned depth;uint32_t seg[AML_MAX_DEPTH]; } aml_path;
typedef struct { aml_path path; uint8_t method,argc; aml_value value; const uint8_t *body; size_t length;
    uint64_t address;unsigned space,region,bit_offset,bit_length,processor,processor_id;
} aml_object;
typedef struct {
    void *ctx;
    int (*read)(void *,unsigned,uint64_t,uint8_t *);
    int (*write)(void *,unsigned,uint64_t,uint8_t);
} aml_region_io;
typedef struct { unsigned count; const aml_region_io *io; aml_object objects[AML_MAX_OBJECTS]; } aml_namespace;
/* Bind only after successful load; caller owns callbacks and authorization. */
void aml_bind_region_io(aml_namespace *,const aml_region_io *);
int aml_load(aml_namespace *,const uint8_t *,size_t);
/* Append a boot definition block. Its bytes must remain mapped. */
int aml_load_table(aml_namespace *,const uint8_t *,size_t);
int aml_eval(const aml_namespace *,const char name[4],const uint64_t *,unsigned,aml_value *);
/* segments is count consecutive 4-byte NameSegs (no dots). */
int aml_eval_path(const aml_namespace *,const char *,unsigned,const uint64_t *,unsigned,aml_value *);
/* Treat a missing root-level method as a successful no-op; malformed or failed methods fail. */
int aml_eval_optional_method(const aml_namespace *,const char name[4],const uint64_t *,unsigned,aml_value *,int *called);
int aml_sleep_types(const aml_namespace *,unsigned,unsigned *,unsigned *);
#endif
