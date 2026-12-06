#ifndef DEVIL_ACPI_CPPC_H
#define DEVIL_ACPI_CPPC_H
#include "aml.h"
#include "acpi_pcc.h"
/* Direct SystemMemory CPPC subset. The caller must authorize and serialize
 * accesses to firmware-owned regions; never infer access from an AML address.
 * PCC uses a separate, exclusively owned type-0 channel. FFH and SystemIO
 * descriptors are deliberately rejected by these backends. */
typedef struct {
    void *ctx;
    int (*read)(void *,uint64_t,unsigned,uint64_t *);
    int (*write)(void *,uint64_t,unsigned,uint64_t);
} acpi_cppc_io;
typedef struct {uint64_t value;unsigned bytes,width,shift;} acpi_cppc_field;
enum {CPPC_HIGH=0,CPPC_NOMINAL,CPPC_NONLINEAR,CPPC_LOW,CPPC_DESIRED,CPPC_MIN,CPPC_MAX,CPPC_ENABLE,CPPC_FIELDS};
typedef struct {acpi_cppc_io io;acpi_pcc *pcc;acpi_cppc_field field[CPPC_FIELDS];unsigned ready;} acpi_cppc;
typedef struct {uint32_t highest,nominal,nonlinear,lowest,desired,min,max;} acpi_cppc_info;
int acpi_cppc_open(acpi_cppc *,const aml_value *,const acpi_cppc_io *);
int acpi_cppc_open_pcc(acpi_cppc *,const aml_value *,acpi_pcc *);
int acpi_cppc_read(const acpi_cppc *,acpi_cppc_info *);
int acpi_cppc_set_desired(const acpi_cppc *,uint32_t);
#endif
