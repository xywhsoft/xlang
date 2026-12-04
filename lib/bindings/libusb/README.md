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
## Device references and descriptors

`Context.enumerate()` returns an array of owning `DeviceReference` objects.
Each reference retains the enumerated device and the context it came from.
It can read descriptors or open that specific device even after the list
and the context's xlang handle are closed. This also distinguishes devices
with identical vendor and product IDs. Use `DeviceReference.close()` when
finished. Coordinate close with operations on the same object.

- `descriptor()` copies the entire `libusb_device_descriptor` record with
  the original field names and widths.
- `bus()`, `address()`, `port()`, `portNumbers()` and `speed()` expose
  libusb topology. The port path is a sequence of unsigned byte values.
- `configuration(index)`, `configurationByValue(value)` and
  `activeConfiguration()` return a libusb status and an optional snapshot.
  The `interfaces`, `alternateSettings` and `endpoints` arrays preserve
  upstream order. Each configuration, alternate setting and endpoint keeps
  its extra bytes, including embedded NULs. USB descriptor numbers and power
  fields retain their native values and units. Snapshots survive closing the
  corresponding device reference.
- `DeviceReference.open()` returns an independent `Device` with the same
  interface and bulk-transfer API as `Context.open(vendor, product)`.

Run `xl run examples/topology.xl` to read device configurations without
opening device handles. It prints `libusb topology ok`. Use
`tools/check_libusb_descriptor_fixture.py` with the staged package root and
matching CLI to exercise duplicate IDs, native descriptor ownership and
failure statuses in JIT and standalone AOT with a fixture backend.
