#include "preset_peer.h"
#include <string.h>

bool xoauth2CheckCleared(const xoauth2client* client)
{
    return !client->sState[0] && !client->sNonce[0] && !client->sVerifier[0] && !client->sChallenge[0]
        && !client->Config.Http && !client->Config.HttpContext;
}

bool xoauth2CheckGoogle(const xoauth2client* client)
{
    const xoauth2config* config = &client->Config;
    return xoauth2CheckCleared(client) && !client->Wechat && !client->pOwnedAuthUrl
        && !client->pOwnedTokenUrl && !client->pOwnedIssuerUrl
        && config->AuthStyle == XOAUTH2_AUTH_BASIC && !config->UsePkce && config->UseNonce
        && config->ClientSecret && !*config->ClientSecret && config->Issuer && config->JwksUrl
        && !strcmp(config->Issuer, "https://accounts.google.com")
        && !strcmp(config->JwksUrl, "https://www.googleapis.com/oauth2/v3/certs");
}

bool xoauth2CheckMicrosoft(const xoauth2client* client)
{
    const xoauth2config* config = &client->Config;
    return xoauth2CheckCleared(client) && config->Issuer && config->ClientSecret == NULL
        && client->pOwnedAuthUrl == config->AuthorizeUrl && client->pOwnedTokenUrl == config->TokenUrl
        && client->pOwnedIssuerUrl == config->Issuer && !strcmp(config->Issuer, "https://login.microsoftonline.com/common/v2.0");
}
