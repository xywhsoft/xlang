#include "xl6_ir_signature_hash_enum.inc"
#include "xl6_ir_rsa_enums.inc"
#include "xl6_ir_x509_records_enums.inc"
#include "xl6_ir_x509_profiles_enums.inc"
#include "xl6_ir_x509_crl_profiles_enums.inc"
#include "xl6_ir_x509_verify_enums.inc"
#include "xl6_ir_x509_crl_policy_enums.inc"
#include "xl6_ir_x509_path_enums.inc"
#include "xl6_ir_tls_identity_enums.inc"
#include "xl6_ir_tls_parameters_enums.inc"
#include "xl6_ir_tls_session_enums.inc"
#include "xl6_ir_tls_transport_enums.inc"
#include "xl6_ir_net_backend_enum.inc"
#include "xl6_ir_net_engine_state_enum.inc"
#include "xl6_ir_net_socket_enums.inc"
#include "xl6_ir_net_frame_status_enum.inc"
#include "xl6_ir_net_proxy_enums.inc"
#include "xl6_ir_tcp_options_enums.inc"
#include "xl6_ir_udp_enums.inc"
#include "xl6_ir_tcp_enums.inc"
#include "xl6_ir_tcp_server_enums.inc"
#include "xl6_ir_http_enums.inc"
#include "xl6_ir_ws_enums.inc"

static const XL6_IrNumericEnumMemberContract xl6IrCurrencyRoundMembers[] = {
    {"towardZero",0,0}, {"halfEven",1,0}, {"halfAwayFromZero",2,0}
};
static const XL6_IrNumericEnumContract xl6IrCurrencyRoundContract = {
    "CurrencyRound",XL6_IR_C_ABI_I64,XL6_IR_INTEGER_TARGET_SIGNED_64,xl6IrCurrencyRoundMembers,3
};
