#ifndef XL6_TEST_FOREIGN_GETTER_BORROW_H
#define XL6_TEST_FOREIGN_GETTER_BORROW_H
#include "test/cases/foreign_managed_view.h"

static inline int managed_const_read(const ManagedRoot* root)
{
    return managed_root_method_read((ManagedRoot*)root);
}

static inline int managed_const_item(const ManagedRoot* root, int index)
{
    return managed_root_read((ManagedRoot*)root) + index;
}
#endif
