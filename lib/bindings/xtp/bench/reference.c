#include "reference.h"
#include <string.h>

void xtpSampleHeap(XtpSample* sample)
{
    xmemdebugsnapshot stats;
    xrtMemDebugSnapshot(&stats);
    *sample = (XtpSample){0, stats.AllocCount, stats.ReallocCount};
}

int xtpReference(size_t count, int scenario, XtpSample* sample)
{
    static const unsigned char input[] = {
        'x','t','p',3,58,0,0,0,0,0,0,0,0,0,0,0,5,0,4,0,20,0,0,0,0,0,0,0,0,0,0,0,
        'p','o','s','t',2,0,1,0,4,0,0,0,2,0,6,0,0,0,'z',0,'a','b','a','a','h','i'
    };
    unsigned char output[sizeof(input)];
    xtpcodecconfig config;
    xtpCodecConfigInit(&config);
    xtpfield fields[] = {
        {{"z", 1}, {(const unsigned char*)"\0ab", 3}}, {{"aa", 2}, {NULL, 0}},
    };
    xtppacket packet = {0};
    packet.Type = XTP_NOTIFY;
    packet.Command = xtpCmdName((xstrview){"post", 4});
    packet.Body = (xbytesview){(const unsigned char*)"hi", 2};
    if (scenario == 0) packet.Params = xtpTable(fields, 2);
    XtpSample before;
    xtpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        bool ok = false;
        size_t size = 0;
        if (scenario == 0)
            ok = xtpEncode(&packet, 1, &config, output, sizeof(output), &size) == XTP_OK && size == 58;
        else if (scenario == 1 || scenario == 2) {
            xtpframeview frame;
            if (xtpDecode((xbytesview){input, sizeof(input)}, &config, &frame) != XTP_OK) return 0;
            if (scenario == 1) ok = frame.Body.Size == 2 && frame.Params.Count == 2;
            else {
                xbytesview found;
                ok = xtpParamFind(&frame.Params, (xstrview){"z", 1}, &found) == XTP_PARAM_FOUND && found.Size == 3;
            }
        } else if (scenario == 3)
            ok = xtpEncodeSize(&packet, 1, &config, &size) == XTP_OK && size == 38;
        else if (scenario >= 4 && scenario <= 7) {
            xtpframeview frame;
            if (xtpDecode((xbytesview){input, sizeof(input)}, &config, &frame) != XTP_OK) return 0;
            if (scenario != 5) {
                xbytesview first, second;
                if (xtpParamAt(&frame.Params, 0, &first) != XTP_PARAM_FOUND || first.Size != 3) return 0;
                if (scenario == 7 && xtpDecode((xbytesview){input, sizeof(input)}, &config, &frame) != XTP_OK)
                    return 0;
                ok = xtpParamAt(&frame.Params, 1, &second) == XTP_PARAM_FOUND && second.Size == 0;
            } else {
                xtpparamiter iter = xtpParams(&frame.Params);
                xtpparamentry item;
                ok = xtpParamNext(&iter, &item) == XTP_PARAM_FOUND && item.Value.Size == 3 &&
                    xtpParamNext(&iter, &item) == XTP_PARAM_FOUND && item.Value.Size == 0 &&
                    xtpParamNext(&iter, &item) == XTP_PARAM_MISSING;
            }
        }
        if (!ok) return 0;
    }
    double elapsed = xrtTimer() - start;
    xtpSampleHeap(sample);
    if (scenario == 0 && memcmp(output, input, sizeof(input))) return 0;
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}
