#include "src/runtime/xl6_value_admission.h"
#include "src/runtime/xl6_value_admission_internal.h"
#include "src/runtime/xl6_value_admission_abi.h"

/* Keep the consuming iterator out of scalar and nullable byte projections. */
typedef struct PrimitiveContext { unsigned int rule; bool nullable; uint64_t identity; } PrimitiveContext;
static bool admits(const xvalue* value, const void* opaque)
{
    const PrimitiveContext* context=opaque;
    return xl6ValueAdmitsV1(value,context->rule,context->nullable,context->identity);
}
xvalue* xl6CollectionCheckedTakeV1(xvalue* source, int container, unsigned int rule, bool nullable, uint64_t identity)
{
    if (rule>XL6_VALUE_ADMIT_CURRENCY || (rule==XL6_VALUE_ADMIT_NONE && nullable))
        return xl6AdmissionFailure(source,NULL,XERR_ARGUMENT);
    const PrimitiveContext context={rule,nullable,identity};
    return xl6AdmissionCollectionTake(source,container,
        rule==XL6_VALUE_ADMIT_NONE || rule==XL6_VALUE_ADMIT_ANY ? NULL : admits,&context);
}
