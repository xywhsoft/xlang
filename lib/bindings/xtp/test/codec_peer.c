#include "xlang_xtp.h"
#include <string.h>

/* Independent native control for batch rollback and pointer lifetimes. */
int xl6XtpCodecProbe(void)
{
    xtpfield fields[] = {
        {{"z", 1}, {(const unsigned char*)"A\0B", 3}},
        {{"note", 4}, {NULL, 0}},
    };
    xtppacket packets[2] = {0};
    packets[0].Type = XTP_NOTIFY;
    packets[0].Command = xtpCmdName((xstrview){"post", 4});
    packets[0].Params = xtpTable(fields, 2);
    packets[1].Type = XTP_REQUEST;
    packets[1].Command = xtpCmdID(42);
    unsigned char output[128], original[128];
    memset(output, 0x5a, sizeof(output));
    memcpy(original, output, sizeof(output));
    size_t size = 123, written = 321;
    if (xtpEncodeSize(packets, 2, NULL, &size) != XTP_E_VALUE || size != 123) return 1;
    if (xtpEncode(packets, 2, NULL, output, sizeof(output), &written) != XTP_E_VALUE ||
        written != 321 || memcmp(output, original, sizeof(output))) return 2;

    packets[1].MessageID = 1;
    if (xtpEncodeSize(packets, 2, NULL, &size) != XTP_OK || size != 90) return 3;
    if (xtpEncode(packets, 2, NULL, output, size - 1, &written) != XTP_E_CAPACITY ||
        written != 321 || memcmp(output, original, sizeof(output))) return 4;
    if (xtpEncode(packets, 2, NULL, output, size, &written) != XTP_OK || written != size) return 5;
    xtpframeview frame;
    unsigned char saved[sizeof(frame)];
    memset(&frame, 0x7f, sizeof(frame));
    memcpy(saved, &frame, sizeof(frame));
    if (xtpDecode((xbytesview){output, size}, NULL, &frame) != XTP_E_LENGTH ||
        memcmp(saved, &frame, sizeof(frame))) return 6;
    if (xtpDecode((xbytesview){output, 58}, NULL, &frame) != XTP_OK ||
        !xtpCommandIsName(&frame.Command, (xstrview){"post", 4})) return 7;
    xtpparamiter it = xtpParams(&frame.Params);
    xtpparamentry entry;
    if (xtpParamNext(&it, &entry) != XTP_PARAM_FOUND || !entry.HasKey || entry.Index ||
        entry.Key.Size != 1 || *entry.Key.Data != 'z' || entry.Value.Size != 3 ||
        entry.Value.Data != output + 51 || memcmp(entry.Value.Data, "A\0B", 3)) return 8;
    if (xtpParamNext(&it, &entry) != XTP_PARAM_FOUND || entry.Index != 1 ||
        !entry.HasKey || entry.Key.Size != 4 || entry.Value.Size) return 9;
    if (xtpParamNext(&it, &entry) != XTP_PARAM_MISSING || entry.HasKey || entry.Value.Data) return 10;
    if (xtpDecode((xbytesview){output + 58, 32}, NULL, &frame) != XTP_OK ||
        frame.MessageID != 1 || frame.Command.As.ID != 42) return 11;
    return 0;
}
