// Test-only Bulk-Only Transport target. No backing store or generic writes.
// Address 254 cannot select a physical USB device.
#include <stdio.h>

static struct {
    char scenario[24];
    const char *phase;
    bool claimed;
} storage;

static void storage_init(void)
{
    const char *value = getenv("XLANG_LIBUSB_FIXTURE_INQUIRY");
    assert(!storage.claimed);
    storage.phase = NULL;
    if (!value || !*value) return;
    assert(strlen(value) < sizeof(storage.scenario));
    strcpy(storage.scenario, value);
    storage.phase = "scan";
}

static bool storage_is(const char *scenario)
{
    return storage.phase && !strcmp(storage.scenario, scenario);
}

static void storage_exit(void)
{
    if (storage.phase) {
        assert(!storage.claimed);
        fprintf(stderr, "storage fixture released after %s\n", storage.phase);
        storage.phase = NULL;
    }
}

static int storage_serial(unsigned char *data, uint16_t size)
{
    const char *serial = storage_is("serial") ? "XLANG-LAB-02" : "XLANG-LAB-01";
    assert(size >= 26);
    data[0] = 26;
    data[1] = LIBUSB_DT_STRING;
    for (unsigned i = 0; i < 12; ++i) {
        data[2 + 2 * i] = (unsigned char)serial[i];
        data[3 + 2 * i] = 0;
    }
    storage.phase = "serial";
    return 26;
}

static int storage_bulk(unsigned char endpoint, unsigned char *data, int length, int *actual,
                        unsigned timeout)
{
    assert(storage.claimed && timeout == 5000);
    if (endpoint == 4) {
        const unsigned char command[31] = {
            'U', 'S', 'B', 'C', 'x', 'l', '0', '1', 36, 0, 0, 0, 0x80, 0, 6, 0x12, 0, 0, 0, 36
        };
        assert(!strcmp(storage.phase, "claim") && length == 31 && !memcmp(data, command, 31));
        storage.phase = "command";
        *actual = storage_is("short-command") ? 30 : 31;
        return 0;
    }
    assert(!strcmp(storage.phase, "data") && endpoint == 0x83 && length == 13);
    memcpy(data, "USBSxl01\0\0\0\0\0", 13);
    if (storage_is("tag")) data[7] = '2';
    if (storage_is("residue")) data[8] = 1;
    if (storage_is("status")) data[12] = 1;
    storage.phase = "status";
    *actual = storage_is("short-status") ? 12 : 13;
    return 0;
}

static int storage_submit(struct libusb_transfer *transfer)
{
    assert(storage.claimed && !strcmp(storage.phase, "command"));
    assert(transfer->type == LIBUSB_TRANSFER_TYPE_BULK && transfer->endpoint == 0x83);
    assert(transfer->length == 64 && transfer->timeout == 5000);
    storage.phase = "submit";
    return storage_is("submit") ? LIBUSB_ERROR_IO : 0;
}

static void storage_complete(struct libusb_transfer *transfer)
{
    assert(storage.claimed && !strcmp(storage.phase, "submit"));
    memset(transfer->buffer, 0, 36);
    memcpy(transfer->buffer + 8, "QEMU    ", 8);
    memset(transfer->buffer + 36, 0xcc, 28);
    transfer->actual_length = storage_is("short-data") ? 35 : 36;
    transfer->status = storage_is("timeout") ? LIBUSB_TRANSFER_TIMED_OUT : LIBUSB_TRANSFER_COMPLETED;
    storage.phase = "data";
}
