/* Build only in the isolated test package. Include the same implementation
 * and pinned SDK test prototypes as the C ownership suite. */
#define XL_MONGO_TEST_POOL_ONLY
#define main xl_mongo_unused_test_main
#include "ownership_test.c"
#undef main

API int xl_test_oidc_request(int kind)
{
    if (!oidc_scope) return -3;
    mongoc_oidc_callback_params_t *params = mongoc_oidc_callback_params_new();
    mongoc_oidc_callback_params_set_user_data(params, oidc_scope->owner);
    if (kind != 0) {
        mongoc_oidc_callback_params_set_username(params, "fixture");
        int64_t deadline = kind == 2 ? 0 : bson_get_monotonic_time() + INT64_C(60000000);
        mongoc_oidc_callback_params_set_timeout(params, deadline);
    }
    mongoc_oidc_credential_t *reply = mongo_oidc_dispatch(params);
    int rc = mongoc_oidc_callback_params_get_cancelled_with_timeout(params) ? -2 : 0;
    if (reply) {
        rc = !strcmp(xl_mongo_oidc_token(reply), "fixture") && xl_mongo_oidc_lifetime(reply) == 4294967297 ? 1 : -1;
        mongoc_oidc_credential_destroy(reply);
    }
    mongoc_oidc_callback_params_destroy(params);
    return rc;
}
