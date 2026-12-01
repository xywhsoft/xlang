#include "11_export_to_c.h"

int main(void)
{
    if (tutorial_add(20, 22) != 42 || tutorial_self_check() != 0)
        return 1;
    if (tutorial_counter != 40 || tutorial_answer != 42)
        return 2;

    tutorial_counter += 2;
    xlir_product_t13 pair = tutorial_pair(41);
    if (tutorial_counter != 42 || pair.e0 != 41 || pair.e1 != 42)
        return 3;

    return 0;
}
