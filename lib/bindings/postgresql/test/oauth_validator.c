/* Test fixture module for the isolated OAuth database and login role. */
#include "postgres.h"
#include "fmgr.h"
#include "libpq/oauth.h"

PG_MODULE_MAGIC;

static bool validate_fixture_token(const ValidatorModuleState *state, const char *token,
                                   const char *role, ValidatorModuleResult *result)
{
    (void)state;
    const char *expected = getenv("XLANG_PG_OAUTH_FIXTURE_EXPECTED");
    if (expected && *expected && strcmp(role, "xlang_oauth_fixture") == 0 &&
        strcmp(token, expected) == 0) {
        result->authn_id = pstrdup(role);
        result->authorized = true;
    }
    return true;
}

const OAuthValidatorCallbacks *_PG_oauth_validator_module_init(void)
{
    static const OAuthValidatorCallbacks callbacks = {
        .magic = PG_OAUTH_VALIDATOR_MAGIC,
        .validate_cb = validate_fixture_token,
    };
    return &callbacks;
}
