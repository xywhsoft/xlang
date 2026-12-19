# libusb

`Context().devices()` enumerates real devices and returns independent
descriptor snapshots. `Context.open(vendorId, productId)` opens the first
matching device. Claim the intended interface before using `readBulk` or
`writeBulk`. Transfers report the native status and actual byte count,
including partial data on timeout. Release the interface after use.

Each context and its devices are used on one thread at a time. A device
retains its native context until the device closes. The Windows target
requires a driver supported by libusb for transfers. On Linux, access is
controlled by the permissions of the corresponding USB device.

`xl run examples/devices.xl` and `xl run test/integration.xl` use the host
enumerator and work when the device list is empty. They do not open or send
traffic to a USB device.
