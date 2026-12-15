#include "reference.h"
#include <string.h>

void xsshSampleHeap(SshSample* sample)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *sample = (SshSample){0, snapshot.AllocCount, snapshot.ReallocCount};
}

int xsshSampleReference(size_t count, int scenario, SshSample* sample)
{
    static const unsigned char packet[] = {'*', 0, 0, 0, 3, 'a', 0, 'b'};
    static const unsigned char value[] = {'a', 0, 'b'};
    unsigned char output[sizeof(packet)];
    memcpy(output, packet, sizeof(packet));
    const xbytesview fields[] = {{value, sizeof(value)}, {packet, sizeof(packet)}};
    const xstrview preferred = {"green,blue,red", 14}, choices = {"red,blue", 8};
    const xstrview banner = {"info\nSSH-2.0-demo\r\n!", 20};
    SshSample before;
    bool ok = true;
    xsshSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0 || scenario == 1) {
            const unsigned char* data = scenario == 0 ? packet : output;
            xsshreader reader = {{data, sizeof(packet)}, 1};
            xbytesview result;
            ok = xrtSshReadString(&reader, &result) == XSSH_OK && result.Data == data + 5 &&
                 result.Size == 3 && reader.Position == 8;
        } else if (scenario == 2 || scenario == 3) {
            xsshwriter writer = {output, sizeof(output), 1};
            ok = xrtSshWriteString(&writer, fields[0]) == XSSH_OK && writer.Size == 8;
        } else if (scenario == 4) {
            xsshreader reader = {{packet, 6}, 1};
            xbytesview unused;
            ok = xrtSshReadString(&reader, &unused) == XSSH_NEED_MORE && reader.Position == 1;
        } else if (scenario == 5) {
            xstrview result;
            ok = xrtSshNameListFirstMatch(preferred, choices, &result) == XSSH_OK &&
                 result.Data == preferred.Data + 6 && result.Size == 4;
        } else if (scenario == 6) {
            xstrview line;
            size_t consumed;
            ok = xrtSshBannerRead(banner, &line, &consumed) == XSSH_OK &&
                 line.Data == banner.Data + 5 && line.Size == 12 && consumed == 19;
        } else if (scenario == 7) {
            xsshwriter writer = {output, sizeof(output), 1};
            ok = xrtSshWriterReserveInputs(&writer, 7, fields, 2) == XSSH_OK;
        } else if (scenario == 8) {
            xsshwriter writer = {output, sizeof(output), 0};
            ok = xrtSshWriteSignedMpint(&writer, fields[0], true) == XSSH_OK && writer.Size == 7;
        } else {
            xsshreader reader;
            ok = xrtSshReaderInit(&reader, fields[1]) && reader.Position == 0;
        }
        if (!ok) return 0;
    }
    double elapsed = xrtTimer() - start;
    xsshSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}
