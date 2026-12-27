# libusb

`Context().devices()` enumerates real devices and returns independent
descriptor snapshots. `Context.open(vendorId, productId)` opens the first
matching device. Claim the intended interface before using `readBulk` or
`writeBulk`. Transfers report the native status and actual byte count,
including partial data on timeout. Release the interface after use.

## Localized USB names

[Run the language example](examples/languages.xl) with no device attached to
decode an English and a Chinese product name. For an open `Device`, use the
string index in its descriptor and a language ID advertised by that device.

```xl
auto status, languages = device.stringLanguages()
if status == libusb.SUCCESS and languages.length > 0 and productIndex > 0 then
    auto result, name = device.readStringText(productIndex, languages[0])
    if result == libusb.SUCCESS then println(name ?? "") end
end
```

`stringLanguages()` reads descriptor zero. `readStringText(index, language)`
requires an index from 1 through 255 and a 16-bit language ID. Both retain
negative libusb statuses on transfer failure. Malformed payloads return
`ERROR_IO` with an empty language list or null text. An empty text descriptor
succeeds and returns an empty string.

`decodeStringLanguages(wire)` and `decodeStringDescriptor(wire)` accept the
complete descriptor including its two-byte header. They reject incorrect
lengths, other descriptor types, empty language tables and malformed UTF-16LE
text with `ValueError`. Text may contain embedded NULs and surrogate pairs.
Use `readStringDescriptor` for the original bytes or a partial transfer.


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

## Device management and synchronous I/O

- `getConfiguration()` returns the native status and configuration value.
  A successful query can return 0 for an unconfigured device.
  `setConfiguration(-1)` requests the unconfigured state.
- `setAlternateSetting()`, `clearHalt()`, `resetDevice()` and the kernel
  driver operations return libusb's status code. `kernelDriverActive()`
  returns 0 or 1 on success and a negative error on failure. Support for
  driver operations depends on the backend. If reset returns
  `ERROR_NOT_FOUND`, close the handle and enumerate again.
- `readBulk()`, `writeBulk()`, `readInterrupt()` and
  `writeInterrupt()` preserve the native status and actual byte count,
  including data or counts returned with a timeout. Zero length is accepted.
- `readControl()` and `writeControl()` take the USB setup fields in
  `bmRequestType`, `bRequest`, `wValue` and `wIndex` order. Select the
  appropriate read or write direction in `bmRequestType`. Successful short
  transfers report the returned byte count. A control error supplies a
  status code with zero transferred bytes.
- `readDescriptor()` and `readStringDescriptor()` return the raw descriptor
  bytes, including its USB header. String descriptor index 0 can read the
  language table. `readAsciiStringDescriptor()` uses libusb's conversion and
  returns the reported bytes without the terminator.

Timeouts for bulk, interrupt and control transfers are in milliseconds.
A zero timeout lets libusb wait without a deadline. Use `Transfer.status`,
`transferred` and `data` to inspect the result.

For caller-owned buffers, `Device.nativeHandle()` provides
`bulkTransfer()`, `interruptTransfer()`, `controlTransfer()`,
`getDescriptor()`, `getStringDescriptor()` and
`getAsciiStringDescriptor()`. The bulk and interrupt methods return
`(status, transferred)`, including the transferred count on a timeout.
Control and descriptor reads return libusb's byte count or error code.
The caller keeps the buffer and can inspect bytes written before a control
error. An ASCII string descriptor's NUL terminator is present in the
buffer when the read succeeds, outside the returned count.

`allocateNativeTransferBuffer()` supplies a general-purpose buffer.
`NativeDeviceHandle.allocateDeviceMemory(size)` supplies a device-owned DMA
allocation when the backend supports it. The same device handle, buffer and
size must be supplied to `freeDeviceMemory()` after all transfers using it
finish. Keep the owning `Device` open until then. The DMA allocation uses
the device allocator and must stay clear of `buffer.free()` and
`TRANSFER_FREE_BUFFER`. Keep the buffer on a free error so that the caller
can handle the error and retry.

Set `XLANG_USB_BUS` and `XLANG_USB_ADDRESS` to select a device and run
`xl run examples/synchronous.xl` to read its standard device descriptor.
The selected device must be accessible through the host libusb driver.
The fixture runner qualifies this example together with the management and
transfer boundary tests without requiring a physical test device.

Use the matching upstream library with `--library` when staging the package.
The device management declarations link directly to its public C functions.

## Asynchronous I/O and events

- Prepare an `AsyncTransfer` with `asyncBulkRead()`, `asyncBulkWrite()`,
  `asyncInterruptRead()`, `asyncInterruptWrite()`, `asyncControlRead()`,
  `asyncControlWrite()`, `asyncIsoRead()` or `asyncIsoWrite()`. Preparation
  retains the device and context. Writes copy the payload into the native
  transfer buffer. Isochronous methods accept a capacity for each packet.
- Call `submit()` with an optional completion callback. Submission and
  cancellation return libusb error codes. A completion supplies the
  `TRANSFER_*` status and actual byte count. `result()` returns an owning
  snapshot with the transferred input bytes. For isochronous requests the
  packet snapshots contain the individual status, requested length, actual
  length and input bytes. A completed transfer can be submitted again.
- Drive events with `Context.handleEvents()` or `AsyncTransfer.handleEvents()`.
  These methods take milliseconds. Use `handleEventsUs()` on either object
  for microsecond timeouts.
  The transfer can drive its retained context after the original context
  handle closes. A timeout of 0 polls, and `-1` uses libusb's blocking
  entry point, which has a 60-second limit in the pinned versions.
  `nextEventTimeout()` gives the next internal deadline in microseconds
  when present. `interruptEvents()` wakes an active handler.
- Completion callbacks run on the thread handling events. They can read
  the result or resubmit a completed transfer. Follow libusb's restriction
  on blocking I/O and recursive event handling from callbacks. A callback
  exception reaches the checked event-handling call.
- `request.wait(timeoutMs)` and `request.waitUs(timeoutUs)` dispatch events
  until the current submission completes. A positive duration uses a single
  monotonic budget, zero polls once and the default `-1` blocks. The event
  handler can dispatch other transfers, so callback time may exceed the budget.
  A host `ERROR_TIMEOUT` leaves the request active. A completed device timeout
  returns `SUCCESS` from the wait and `TRANSFER_TIMED_OUT` in `result().status`.
  Other event errors, including interruption, return to the caller.
- Waiting before submission returns `ERROR_NOT_FOUND`. Only one waiter is
  supported per transfer. Recursive waits from callbacks and attempts under
  an event lock return `ERROR_BUSY`. A completion callback can close the
  request or submit it again. The original wait still finishes and the
  result then belongs to the latest submission. A callback exception
  propagates after releasing the waiter's reference.
- For an address selected with `XLANG_USB_BUS` and `XLANG_USB_ADDRESS`,
  `examples/descriptor_deadline.xl` reads the standard descriptor, cancels
  on host timeout and waits for the cancellation to complete. To test
  asynchronous interrupt cancellation in isolation, start a Linux guest with
  `-device qemu-xhci,id=xhci -device usb-tablet,bus=xhci.0`, load xHCI
  without binding a HID driver, then run `tools/check_libusb_qemu.py`
  with `--cli` and `--package-root`. It uses the packaged vendor library.
- `examples/storage_inquiry.xl` queries the vendor of a dedicated QEMU
  USB disk using SCSI INQUIRY. It checks the interface and serial before
  claiming the device. It sends a command, reads the short data packet
  asynchronously, then matches the status tag and residue. No sector I/O,
  driver detachment or reset is involved.
  Add `-blockdev driver=null-co,node-name=lab,size=16777216,read-only=on`
  and `-device usb-storage,bus=xhci.0,drive=lab,serial=XLANG-LAB-01`
  to the tablet guest. Leave the storage interface unbound and pass
  `--storage` to the guest checker. It supplies the bus, address and
  fixture identifier to both JIT and standalone programs. For the combined
  hotplug test pass `--storage` to the host driver
  `tools/run_libusb_hotplug_qemu.py` as well, with a guest that runs the
  checker using `--hotplug --storage` and exports `hotplug.json`.
- For offline coverage, run `tools/check_libusb_descriptor_fixture.py`
  with `--cli` and `--package-root`. It runs the same storage example with
  a private backend at mock address 254. The backend accepts exactly the
  31-byte INQUIRY request. It returns 36 valid bytes in a 64-byte buffer
  and a matching 13-byte status. The other 13 scenarios reject a wrong
  device, protocol, endpoint, serial or driver state, a short command,
  failed submission, short data, timeout, wrong tag, nonzero residue,
  failed status or a short status packet. The checker verifies the error
  and release of transfers, interfaces and device references in each run.
  These checks exercise the binding and example, without testing a host
  driver or replacing the separate QEMU run.
- An active transfer returns `ERROR_BUSY` from `close()`. Call `cancel()`
  and handle events until its terminal completion before closing. Dropping
  an active xlang handle requests cancellation. A native reference retains
  its buffer and device through the completion. Keep driving events until
  submitted transfers finish, including after their xlang handles are
  dropped. Serialize public operations on each transfer.

Set `XLANG_USB_BUS` and `XLANG_USB_ADDRESS` and run
`xl run examples/asynchronous.xl` to read the selected device's standard
descriptor. The deterministic fixture exercises partial cancellation,
failed submission, resubmission, and closing parent handles before native
completion. When staging against a separate matched xlang SDK, pass its
include directory with `--runtime-include`.

### 逐包检查等时传输

[丢包统计](examples/audio_dropouts.xl) 用三条模拟记录演示音频质量检查，无需 USB 设备。
本次请求整体成功，第二包超时，第三包成功但短于请求长度。三包报告 400 字节，其中
336 字节来自成功的包。预期输出 `Audio stream lost 1 packet, 336 usable bytes`。

`AsyncResult.ok()` 仅报告整体传输状态。等时传输应调用 `isoSummary()` 取得独立快照。
`completedPackets` 和 `failedPackets` 按每包状态统计，`shortPackets` 只统计成功的短包。
`requestedBytes` 为请求总量，`actualBytes` 包括错误包仍报告的部分长度，
`completedBytes` 只累加状态为 `TRANSFER_COMPLETED` 的包。汇总的 `ok()` 要求整体成功且无失败包。
没有等时包时返回 null。读取接收数据仍需逐包检查 `packet.ok()` 并使用 `packet.data`。

等时输出专项在无 USB 直通的 Linux QEMU 来宾内运行。用
`-audiodev none,id=silent -device usb-audio,id=audio,bus=xhci.0,port=3,audiodev=silent,serial=XLANG-ISO-01`
添加静音设备，保留用于原有检查的 xHCI 控制器和虚拟数位板。给来宾的
`tools/check_libusb_qemu.py` 增加 `--audio`。若通过 `tools/run_libusb_hotplug_qemu.py`
启动热插拔检查，主机和来宾都传入 `--audio`。保持接口 1 未绑定内核驱动。
`test/qemu_audio.xl` 核对序列号和接口描述符，发送 8 个 192 字节的静音包，再恢复备用设置 0。
这项检查不验证物理音频设备、音质或实时调度。

### Inspecting and reusing transfers

`AsyncTransfer.configuration()` returns a copy of the transfer's flags,
endpoint, type, direction, native buffer length, reserved payload capacity,
timeout in milliseconds and number of isochronous packets. The native length
includes the setup header for control transfers. `device()` returns a retained
alias for the same open device. Close it independently when it is no longer
needed.

- `setTimeoutMs()` changes the timeout for the next submission. A value of
  zero disables that timeout. A timeout change preserves a completed result.
- `prepareRead(length)` changes the requested input length for bulk,
  interrupt and bulk-stream transfers within the reserved capacity.
  `prepareWrite(data)` copies outbound bytes into the reserved buffer and
  sets the requested length. For an isochronous write, supply exactly the
  combined length of the configured packets.
- `prepareControl(setup, data)` replaces a control request within its
  capacity. The setup's request type determines the direction. Pass no data
  for a read, and exactly `wLength` bytes for a write.
- `setIsoPacketLengths(lengths)` changes individual packet lengths within the
  original capacity and packet count. `isoPacketDescriptor(index)` reads the
  requested length without copying data, including during a pending transfer.
  Its `hasResult` field identifies when actual length and status are present.

Successful buffer or packet changes invalidate the transfer's current result.
Previously returned snapshots retain their data. Changes return `ERROR_BUSY`
while that transfer is active. Changes that copy bytes into attached device
memory also return `ERROR_BUSY` while another transfer uses the allocation.

### Native asynchronous transfers

`allocateNativeTransfer(isoPacketCapacity)` returns a caller-owned libusb
transfer. The fields, fill helpers, packet descriptors, control setup view,
stream ID and submission methods follow the native header. Assign
`isoPacketCount` within the count originally allocated. The control setup view
stores its 16-bit fields in little-endian order. Use `cpuToLe16()` and
`le16ToCpu()` when accessing those fields.

- `Device.nativeHandle()` borrows the open device handle. Keep its owning
  `Device` and the event context alive through completion. Keep transfer
  buffers and data supplied to `setUserData()` alive for the same interval. Buffer offsets and
  transfer lengths must fit the actual allocation.
- A named, capture-free xlang function with a no-raise body can be used as the
  native completion callback. Its parameter is the same `NativeTransfer`,
  with `status`, `actualLength` and `userData()` available during completion.
  Keep the callback code resident and drive events until it returns, including
  after a successful cancellation request. Use `AsyncTransfer.submit()` for
  closures with managed captures.
- With `TRANSFER_FREE_BUFFER`, libusb frees the buffer when freeing the
  transfer. `allocateNativeTransferBuffer()` uses the heap used by the staged
  vendor's `free()`. It returns null on exhaustion or when the Windows vendor
  heap could not be identified. A buffer allocated by this function can also
  be freed explicitly through `buffer.free()` while the caller owns it. DMA,
  xlang-managed bytes and pointers into the middle of a buffer have their own
  lifetime and must stay clear of this flag.
- `TRANSFER_FREE_TRANSFER` transfers ownership on successful submission.
  libusb frees the transfer after the callback returns. After cancellation,
  continue handling events through the completion. After a failed submission,
  the caller still owns the transfer. Without this flag, call
  `freeNativeTransfer()` after the final completion or once an unsubmitted
  transfer is no longer needed.

Run `xl run examples/native_transfer.xl` to exercise the native callback,
control setup bytes and vendor-owned buffer release. This example uses an
allocated transfer without submitting it to a USB device.

### Bulk streams, device memory and WinUSB RAW_IO

- Claim the relevant interfaces before calling
  `Device.allocateStreams(requested, endpoints)`. Pass the endpoint addresses
  as bytes, including both directions of a protocol pair when required.
  A positive status gives the actual allocation and a `BulkStreams` owner.
  The driver may return fewer streams than requested. IDs run from 1 through
  `count()`. `read()` and `write()` prepare ordinary `AsyncTransfer` objects
  for that group. Use `streamId()` to inspect a transfer's ID and
  `setStreamId()` to change it while the transfer is idle or completed.
  Close the group's transfers before closing the group and releasing its
  interfaces. libusb frees streams automatically when an interface is released.
- `Device.allocateMemory(size)` returns a `DeviceMemory` owner when libusb
  can allocate persistent DMA memory. A null result covers unsupported
  drivers and failed allocations. `AsyncTransfer.useDeviceMemory(memory, offset)`
  attaches a slice of the allocation to an idle transfer on the same device
  handle. It takes the place of the temporary transfer buffer. A control
  transfer reserves the first eight bytes of its slice for the setup header.
  Outbound data is copied into the allocation by default. Pass
  `copyOutbound=false` if the outbound payload is already in the slice.
  Initialize outbound bytes before submission and choose disjoint slices for
  simultaneous transfers. Each submission reserves its original capacity
  plus any control header. Adjacent slices can run together. Overlap
  returns `ERROR_BUSY` until completion, including after requesting
  cancellation. Restore a reused control header with `prepareControl()`
  before resubmitting. The adapter rejects a direction or byte count
  inconsistent with the prepared request. Device-memory `read()` and `write()` still require the
  entire allocation to be idle.
- `tryResult()` returns a copy status and an optional owning snapshot.
  Idle transfers return `ERROR_NOT_FOUND`. Pending transfers and input
  snapshots overlapping active DMA return `ERROR_BUSY`. For isochronous input,
  the slice stays reserved from the first packet copy through the last.
  Overlapping transfers cannot replace later packets mid-copy. Other slices
  remain available, and copy errors release the reservation. Check the transfer
  and packet statuses separately after a successful copy. `result()`
  returns null before completion and raises on copy errors. Save the
  result **before** reusing its bytes. A later submission may overwrite
  the slice. See [bulk streams](examples/bulk_streams.xl) and the
  [shared memory tests](test/advanced_io_fixture.xl).
- Both owners retain the device and return `ERROR_BUSY` from `close()` while
  transfers still reference them. Explicit close preserves native release
  errors so that you can retry. Dropping an owner defers native release
  until its last transfer closes. Serialize operations on each owner and
  coordinate concurrent transfers sharing an allocation.
- `endpointSupportsRawIo()` returns 1 for a supported endpoint, 0 for an
  unsupported endpoint, or a negative error. `setRawIo()` enables or disables
  WinUSB RAW_IO, and `maxRawIoTransferSize()` returns the byte limit or a
  negative error. Claim the interface before using these methods and change
  the mode only while its endpoint is idle. Transfer lengths must be a
  multiple of the endpoint packet size and at most the returned byte limit.
  The pinned libusb 1.0.29 package returns `ERROR_NOT_SUPPORTED` from all
  three methods. [libusb 1.0.30 device and transfer contracts](https://github.com/libusb/libusb/blob/v1.0.30/libusb/core.c)

Set `XLANG_USB_BUS`, `XLANG_USB_ADDRESS` and `XLANG_USB_INTERFACE` to run
`xl run examples/bulk_streams.xl` with a compatible device exposing stream
endpoints `0x83` and `0x04`.

## Hotplug and external polling

`libusb.hasCapability(libusb.CAP_HAS_HOTPLUG)` checks the loaded backend.
`Context.subscribeHotplug(callback, events, flags, vendorId, productId,
deviceClass)` returns the native status and a `HotplugWatch` on success.
The default event mask includes arrivals and departures. Use
`HOTPLUG_MATCH_ANY` for an unrestricted device filter and `HOTPLUG_ENUMERATE`
to ask libusb to report matching devices already present during registration.
Enumeration may overlap arrival notifications, so callbacks should tolerate
duplicate arrivals. The callback receives an owning `DeviceReference` for
the exact device and the native event code. It can keep the reference after
returning and close it when finished. A departure event does not make an
unplugged device usable again.

Keep the watch alive while receiving events. `watch.close()` unregisters it,
and a nonzero callback result unregisters it during event dispatch. libusb
ignores the callback result for initial enumeration. `watch.active()` reports
whether the watch still receives events, and `watch.nativeHandle()` returns
its native registration ID while active. The watch retains the native context
until closed. Serialize public operations on each watch and keep driving
events through the context for later changes. A callback already in progress
can finish after `close()`. Use explicit `close()` for a callback that captures
its own watch. Avoid blocking USB I/O and recursive event handling in callbacks.

`Context.pollDescriptors()` returns a status and a copied array of `fd` /
`events` pairs. Monitor the whole set with the host poll API, and call
`handleEvents(0)` when a descriptor is ready or `nextEventTimeout()` expires.
`pollDescriptorsHandleTimeouts()` reports whether the polling descriptors
also signal transfer timeouts. Retake the snapshot when the device set's
open handles change. A competing event handler can cause `ERROR_BUSY` during
snapshot acquisition. Windows reports `ERROR_NOT_SUPPORTED` for descriptor
snapshots. Use `handleEvents()` on that backend.

Run `xl run examples/hotplug.xl` to list existing matching devices and watch
briefly for arrivals and departures. The sample inspects bus and address only.

## Configuring an external event loop

- `setPollNotifiers(added?, removed?)` installs two independent closures on
  POSIX. The addition callback receives an `fd` and its native `events`
  bitmask. The removal callback receives the `fd`. Take an initial snapshot
  with `pollDescriptors()`. New notifications are delivered when libusb
  changes the set, on the thread causing the change, including removal during
  context teardown when libusb emits it. Passing both callbacks as `null`
  clears the registration. A callback already in progress can finish after a
  replacement. Windows returns `ERROR_NOT_SUPPORTED`.
- `withEventLock(action)` and `tryWithEventLock(action)` execute the action
  under libusb's event lock, release it on return or exception, and propagate
  the action's status. The non-blocking form returns `ERROR_BUSY` on
  contention. Use `eventHandlingOk()` in the lock scope to detect when
  libusb asks the handler to pause. With the event lock held, read the poll
  descriptors and monitor them through the host's polling API. Run
  `handleEventsLocked(0)` when an fd becomes ready or the deadline expires.
  Its optional timeout is in microseconds.
- `withEventWaitersLock(action)` runs an action under the waiters lock.
  Within it, check `eventHandlerActive()` and call `waitForEvent(timeoutUs)`
  while a different thread is handling events. The native return code is 0
  for a notification and 1 for a timeout. The default `-1` passes a null
  timeout for an unlimited wait. On Windows, long finite waits continue with
  the remaining duration after each native wait expires. Keep blocking USB
  I/O and device close outside the two lock scopes.
- `createEventCompletion()` creates a flag bound to this native context.
  The flag's `handleEvents(timeoutUs)` uses libusb's completion-aware event
  handling. Set or clear the flag with `setCompleted()` from a transfer
  callback for that context or inside `withEventLock()`. `completed()` is
  safe to read from either thread while the flag is alive. An already set
  flag allows libusb to skip event waiting. Close the flag when done.

`handleEvents()`, `handleEventsUs()`, `handleEventsLocked()` and
`EventCompletion.handleEvents()` each perform one libusb event step.
Finite poll waits pass at most 2,147,483,647 milliseconds to libusb because
the pinned versions convert the timeout to a signed integer in milliseconds.
The microsecond methods preserve the fractional part within that range.
libusb can round the wait to milliseconds and return earlier on an event or a
transfer deadline. Drive another event step if the operation is still pending.

Poll notifier closures can update the host poll set or replace the
registration. Follow libusb's callback restrictions for blocking operations.
An error raised by a notifier during device open reaches the open caller
after the binding closes any device the backend already opened. Clear
callbacks explicitly when they capture the context and no longer need
notifications.

Run `xl run examples/event_loop.xl` to exercise the lock-aware polling
and waiter APIs on the current backend.

## Supplemental descriptors

`Device.bosDescriptor()` returns a status and an owning BOS snapshot. The
read uses standard USB descriptor requests and may block. The snapshot
keeps the header and all capability records in their native order. It
remains usable after the device and context close. `BosCapability.wireBytes()`
keeps all original bytes, including unknown capabilities. `capabilityData()`
returns an owning copy of the payload with the three header bytes omitted.

Use the `BT_*` constants to select `usb20Extension()`, `superSpeed()`,
`superSpeedPlus()`, `containerId()`, or `platform()`. Each decoder uses the
matching libusb parser and preserves its status. The SuperSpeedPlus result
includes every parsed lane and sublink field. UUIDs and platform data are
returned as bytes, preserving zero bytes and native byte order. A captured
capability can also be decoded offline with `BosCapability(wireBytes)`.

`EndpointDescriptor.superSpeedCompanion()` parses the saved extra bytes
with the upstream decoder. `decodeSuperSpeedEndpointCompanion(extra)`
provides the same operation for captured bytes. `DeviceReference` exposes
`interfaceAssociations(index)` and `activeInterfaceAssociations()`. The
association methods return an empty array for a configuration with no
associations and `null` on error. For two-result methods with a C record,
inspect the status before reading the record fields.

Set `XLANG_USB_BUS` and `XLANG_USB_ADDRESS` and run `xl run examples/bos.xl`
to inspect an accessible device. The sample prints the BOS size and each
capability type and payload size.

## Device topology and backend queries

- `Device.reference()` retains the device behind an open handle. The
  resulting `DeviceReference` remains valid after closing the handle.
  `DeviceReference.parent()` resolves the same device instance in a fresh
  enumeration and retains its parent before releasing the list. Success
  with `null` means no parent was available. A device that has left the
  enumeration returns `ERROR_NO_DEVICE` even if its address was reused.
- `portNumbers(capacity)` returns the native count and port bytes and
  preserves `ERROR_OVERFLOW` for a buffer that is too small. `portPath()`
  provides the same lookup with the upstream legacy capacity range. The
  original `portNumbers()` still returns the path directly.
- `maxPacketSize()` gives the raw `wMaxPacketSize`. `maxIsoPacketSize()`
  returns the native size per service interval. For a specific interface
  and alternate setting use `maxAltPacketSize()`. These queries preserve
  the native negative errors.
- `deviceString(kind, capacity)` reads the UTF-8 manufacturer, product or
  serial number using the system backend, without opening a device handle.
  A positive result gives the full byte count including the NUL even when
  the returned text was truncated at a UTF-8 character boundary. A capacity
  of 0 asks for the required size and returns `null` for the text. An empty
  device string is returned as `""`. The driver-dependent operation can
  block. `sessionData()` returns the native unsigned backend identifier.
  Both interfaces require libusb 1.0.30 and return `ERROR_NOT_SUPPORTED`
  with the pinned 1.0.29 SDK. The identifier is meaningful within the
  backend's device tree.
- `backendVersion()` returns all runtime version fields. `nativeApiVersion()`
  returns the API level of the SDK used to compile the bridge.
  `Context.openFirst()` exposes the native first-match VID/PID helper with
  a nullable result. Use `Context.open()` for detailed open errors.

Run `xl run examples/device_queries.xl` to inspect parent relationships and
available product strings on the current backend.

## Context options, system handles and localized errors

- Pass an ordered array of `InitOption(kind, value)` to `Context()`.
  `OPTION_LOG_LEVEL` takes a `LOG_LEVEL_*` value. The backend options
  `OPTION_USE_USBDK` and `OPTION_NO_DEVICE_DISCOVERY` take no value.
  `OPTION_WEAK_AUTHORITY` is the upstream alias for the latter. Use those
  options during initialization when selecting UsbDk on Windows or disabling
  discovery on Linux. The backend's error code is preserved if the option
  is unavailable.
- `Context.setLogLevel()` applies the native log-level option to an open
  context. `setDebug()` exposes the deprecated no-result form.
  `Context.setBackendOption()` exposes the native no-argument option setter.
  `setDefaultLogLevel()` and `setDefaultBackendOption()` call the corresponding
  process-default options. For the backend choice of a single context, pass
  an initialization option instead of changing process defaults.
- `Context.wrapSystemDevice(c_intptr handle)` returns the native status and a
  nullable `Device`. On Linux, pass a file descriptor already opened on a USB
  device node. Keep the descriptor open until the wrapped device, its
  references and all its transfers are closed. The caller owns and closes
  the descriptor. A reference to a wrapped device supports descriptor
  queries and keeps the original handle alive. Its `open()` reports
  `ERROR_NOT_SUPPORTED`. The pinned Windows driver also returns that status
  for `wrapSystemDevice`. [libusb context and device handle contracts](https://github.com/libusb/libusb/blob/v1.0.30/libusb/core.c)
- `setLocale()` selects the process-wide libusb message language and
  `errorMessage()` returns the UTF-8 message as an xlang string.
  `errorName()` continues to give the symbolic error name. Set the locale
  once at startup when a process should use one language consistently.

Run `xl run examples/context_options.xl` to configure a context and compare
localized messages. The example requires no connected device.

### Logging callbacks

Pass `logCallback=` to `Context()` to observe initialization messages.
`OPTION_LOG_CB` can mark the position of that callback in an ordered
initialization list. Its integer field is zero.
`Context.setLogCallback()` replaces or clears a context callback.
`setGlobalLogCallback()` manages the process-wide callback. The
`LOG_CB_GLOBAL` and `LOG_CB_CONTEXT` flags can be combined when setting
both with `Context.setLogCallback()`. A process callback remains active
until it is replaced or cleared.

The callback receives the native context identity, log level and a copied
message. The context identity is null for process-wide deliveries and
is valid for identification during the callback. The backend may make
both deliveries for one message. It calls the logger on the originating
thread, including during initialization or shutdown. Keep the logger
short, synchronize shared callback state, and avoid reentering libusb.
Install or clear the process-wide hook while other libusb activity is
quiescent. Replacement of an existing handler retains any active
registration until its invocation returns. A callback exception adds to
`logCallbackFailures()` and lets the originating USB operation finish.

Set `XLANG_USB_SHOW_LOG=1` and run `xl run examples/logging.xl` to display
native startup and enumeration messages. The build options of the loaded libusb and the
`LIBUSB_DEBUG` environment variable control which messages are emitted.
[libusb logging contract](https://github.com/libusb/libusb/blob/v1.0.30/libusb/core.c)

### Shared default context

`Context.sharedDefault(options, logCallback)` acquires the native libusb
default context. The first acquisition supplies the initialization options.
Further acquisitions share its USB state and ignore their new initialization
options and logger. Each wrapper can close independently. Retained devices,
references, watches and transfers keep the shared context alive until their
own cleanup completes. `Context()` continues to open a separate context.

`setDefaultLogCallback()` sets the process-wide logger, the logger of the
current managed default or its implicit fallback, and a preset for future
contexts. An explicit initialization logger or an `OPTION_LOG_CB` marker
overrides the preset on a newly created context. Passing null clears the
preset and the process-wide and currently effective registrations.

The default scope acquires one native initialization reference. When it
releases that reference, it detaches its poll and context log hooks before
calling `libusb_exit(NULL)`. If native callers also hold the default
context, their initialization references remain valid. Coordinate
changes to the native logger and poll hooks with any other libusb
users in the same process. Run `xl run examples/shared_default.xl` to
enumerate through a surviving wrapper after another closes.

### USB constants and transfer setup

- Public USB class codes, standard requests, endpoint and isochronous
  attributes, masks, transfer types and flags are available as compile-time
  constants. The package keeps one set of wire identifiers across the pinned
  SDKs, including USB classes first named by libusb 1.0.30. Use
  `nativeApiVersion()` and the device or backend capability APIs for
  feature detection.
- `ControlSetup` contains the fields of a USB control setup packet in host
  byte order. `encodeControlSetup()` emits the eight-byte wire packet.
  `decodeControlSetup()` reads that header from a standalone packet or a
  larger control buffer. `cpuToLe16()` and `le16ToCpu()` expose libusb's
  inline conversions. Run `xl run examples/control_setup.xl` to round-trip
  a standard GET_DESCRIPTOR request without a device.
- `AsyncTransfer.controlSetup()` reads the current control header.
  `controlData()` copies the prepared outbound payload or the bytes
  actually received on completion. Input reads before completion and any
  payload read while a transfer is pending return `ERROR_BUSY`.
- `AsyncTransfer.setIsoPacketLengths()` sets one length for all packets,
  within the original buffer capacity, and clears any previous completion.
  `isoPacketBuffer(index)` copies a prepared outbound packet or the bytes
  actually received for an inbound packet. The `simple=true` lookup requires
  equal packet lengths. As with control payload reads, a device-memory
  allocation must be available for CPU access. Managed transfers retain
  their own buffers and use `close()` for release.
