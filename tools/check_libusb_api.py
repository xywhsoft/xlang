"""Check a staged libusb package against the C functions, inline helpers and endian alias in its SDK."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess


# Each line gives a public xlang call and the upstream operations it uses.
# Cleanup functions are attributed to the operation owning the result.
BINDINGS = """
Context.create init init_context
Context.close exit
Context.devices get_device_list free_device_list
Context.openFirst open_device_with_vid_pid
Context.wrapSystemDevice wrap_sys_device
Context.setLogCallback set_log_cb
Context.setDebug set_debug
Context.setLogLevel set_option
Context.setBackendOption set_option
Context.pollDescriptors get_pollfds free_pollfds
Context.pollDescriptorsHandleTimeouts pollfds_handle_timeouts
Context.setPollNotifiers set_pollfd_notifiers
Context.nextEventTimeout get_next_timeout
Context.handleEvents handle_events handle_events_timeout
Context.handleEventsLocked handle_events_locked
Context.withEventLock lock_events unlock_events
Context.tryWithEventLock try_lock_events unlock_events
Context.withEventWaitersLock lock_event_waiters unlock_event_waiters
Context.waitForEvent wait_for_event
Context.eventHandlingOk event_handling_ok
Context.eventHandlerActive event_handler_active
Context.interruptEvents interrupt_event_handler
Context.subscribeHotplug hotplug_register_callback
HotplugWatch.active hotplug_get_user_data
HotplugWatch.close hotplug_deregister_callback
EventCompletion.handleEvents handle_events_completed handle_events_timeout_completed
hasCapability has_capability
errorName error_name
errorMessage strerror
setLocale setlocale
backendVersion get_version
Device.close close
Device.reference get_device ref_device
Device.claimInterface claim_interface
Device.releaseInterface release_interface
Device.getConfiguration get_configuration
Device.setConfiguration set_configuration
Device.setAlternateSetting set_interface_alt_setting
Device.clearHalt clear_halt
Device.resetDevice reset_device
Device.setAutoDetachKernelDriver set_auto_detach_kernel_driver
Device.kernelDriverActive kernel_driver_active
Device.detachKernelDriver detach_kernel_driver
Device.attachKernelDriver attach_kernel_driver
Device.allocateStreams alloc_streams
BulkStreams.close free_streams
Device.endpointSupportsRawIo endpoint_supports_raw_io
Device.setRawIo endpoint_set_raw_io
Device.maxRawIoTransferSize get_max_raw_io_transfer_size
Device.bosDescriptor get_bos_descriptor free_bos_descriptor
BosCapability.containerId get_container_id_descriptor free_container_id_descriptor
BosCapability.platform get_platform_descriptor free_platform_descriptor
BosCapability.usb20Extension get_usb_2_0_extension_descriptor free_usb_2_0_extension_descriptor
BosCapability.superSpeed get_ss_usb_device_capability_descriptor free_ss_usb_device_capability_descriptor
BosCapability.superSpeedPlus get_ssplus_usb_device_capability_descriptor free_ssplus_usb_device_capability_descriptor
EndpointDescriptor.superSpeedCompanion get_ss_endpoint_companion_descriptor free_ss_endpoint_companion_descriptor
DeviceReference.descriptor get_device_descriptor
DeviceReference.bus get_bus_number
DeviceReference.address get_device_address
DeviceReference.port get_port_number
DeviceReference.speed get_device_speed
DeviceReference.portNumbers get_port_numbers
DeviceReference.portPath get_port_path
DeviceReference.parent get_parent
DeviceReference.maxPacketSize get_max_packet_size
DeviceReference.maxIsoPacketSize get_max_iso_packet_size
DeviceReference.maxAltPacketSize get_max_alt_packet_size
DeviceReference.sessionData get_session_data
DeviceReference.deviceString get_device_string
DeviceReference.configuration get_config_descriptor free_config_descriptor
DeviceReference.activeConfiguration get_active_config_descriptor free_config_descriptor
DeviceReference.configurationByValue get_config_descriptor_by_value free_config_descriptor
DeviceReference.interfaceAssociations get_interface_association_descriptors free_interface_association_descriptors
DeviceReference.activeInterfaceAssociations get_active_interface_association_descriptors free_interface_association_descriptors
DeviceReference.open open
DeviceReference.close unref_device
NativeDeviceHandle.bulkTransfer bulk_transfer
NativeDeviceHandle.interruptTransfer interrupt_transfer
NativeDeviceHandle.controlTransfer control_transfer
NativeDeviceHandle.getDescriptor get_descriptor
NativeDeviceHandle.getStringDescriptor get_string_descriptor
NativeDeviceHandle.getAsciiStringDescriptor get_string_descriptor_ascii
NativeDeviceHandle.allocateDeviceMemory dev_mem_alloc
NativeDeviceHandle.freeDeviceMemory dev_mem_free
allocateNativeTransfer alloc_transfer
freeNativeTransfer free_transfer
NativeTransfer.submit submit_transfer
NativeTransfer.cancel cancel_transfer
NativeTransfer.fillBulk fill_bulk_transfer
NativeTransfer.fillBulkStream fill_bulk_stream_transfer
NativeTransfer.fillControl fill_control_transfer
NativeTransfer.fillInterrupt fill_interrupt_transfer
NativeTransfer.fillIso fill_iso_transfer
NativeTransfer.controlData control_transfer_get_data
NativeTransfer.controlSetup control_transfer_get_setup
NativeTransfer.setIsoPacketLengths set_iso_packet_lengths
NativeTransfer.isoPacketBuffer get_iso_packet_buffer
NativeTransfer.isoPacketBufferSimple get_iso_packet_buffer_simple
NativeTransfer.setStreamId transfer_set_stream_id
NativeTransfer.streamId transfer_get_stream_id
NativeTransferBuffer.fillControlSetup fill_control_setup
cpuToLe16 cpu_to_le16
le16ToCpu le16_to_cpu
"""

SDK = {
    'win_x64': ('1.0.30', 'a61260ab145b051b86df2b0575956f01810190abe2c7df6aca831c33bdc8082c'),
    'linux_x64': ('1.0.29', '8c77e192d53960966c42d5f6ef204e3be88c9ff3ca431acdd5c6039689b3fe0b'),
}
WINDOWS_ONLY = {'libusb_endpoint_set_raw_io', 'libusb_endpoint_supports_raw_io',
                'libusb_get_max_raw_io_transfer_size', 'libusb_get_device_string', 'libusb_get_session_data'}
NO_WINDOWS_POLL = {'libusb_get_pollfds', 'libusb_free_pollfds', 'libusb_set_pollfd_notifiers'}
EQUIVALENTS = {
    'libusb_init': ('libusb_init_context', 'self.handle = _create()'),
    'libusb_get_port_path': ('libusb_get_port_numbers', 'return self.portNumbers(capacity)'),
    'libusb_set_debug': ('libusb_set_option', 'self.setLogLevel(level)'),
}


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def symbols(path, windows, imports):
    command = ['objdump', '-p'] if windows else ['nm', '-D', '--undefined-only' if imports else '--defined-only']
    output = subprocess.check_output([*command, str(path)], timeout=60).decode('utf-8', 'replace')
    return set(re.findall(r'\b(libusb_\w+)\s*$', output, re.M))


def public_calls(source):
    result = set()
    for cls, body in re.findall(r'^export (?:extern "[^"]+" )?class (\w+)[^\n]*\n(.*?)^end$', source, re.M | re.S):
        for name in re.findall(r'^    (?:static |extern [^\n]*? )?(?:func )?(\w+)\(', body, re.M):
            result.add(f'{cls}.{name}')
    result.update(re.findall(r'^export (?:extern [^\n]*? )?func (\w+)\(', source, re.M))
    return result


def verify(root):
    package = root / 'libusb'
    manifest = package / 'xlang.package.json'
    data = json.loads(manifest.read_text(encoding='utf-8'))
    platform = data['native']['platform']
    windows = platform == 'win_x64'
    version, expected = SDK[platform]
    header = package / 'include/libusb.h'
    if sha256(header) != expected:
        raise ValueError(f'Expected libusb {version} header for {platform}')
    text = re.sub(r'/\*.*?\*/|//[^\n]*', '', header.read_text(encoding='utf-8'), flags=re.S)
    functions = set(re.findall(r'\bLIBUSB_CALLV?\s+(libusb_\w+)\s*\(', text))
    inline = set(re.findall(r'^static inline [^\n(]+?\b(libusb_\w+)\s*\(', text, re.M))
    aliases = dict(re.findall(r'^#define\s+(libusb_\w+)\s+(libusb_\w+)', text, re.M))
    public = functions | inline | aliases.keys()
    if len(inline) != 14 or aliases != {'libusb_le16_to_cpu': 'libusb_cpu_to_le16'}:
        raise ValueError('Unexpected header-only interface')
    sdk = package / 'native' / ('libusb-1.0.dll' if windows else 'libusb-1.0.so.0')
    bridge = package / 'native' / data['native']['loadName']
    exports = symbols(sdk, windows, False)
    imports = symbols(bridge, windows, True)
    if functions != exports or imports - exports:
        raise ValueError(f'Unexpected SDK symbols: {sorted((functions ^ exports) | (imports - exports))}')
    sources = [package / path for path in data['artifact']['xlSources']]
    source = '\n'.join(path.read_text(encoding='utf-8') for path in sources)
    calls = public_calls(source)
    direct = set(re.findall(r'\bextern "(libusb_\w+)" [^\n]*?\bfunc \w+\(', source))
    if direct - public or (inline | aliases.keys()) - direct:
        raise ValueError('Unexpected direct declarations or unbound header-only functions')
    mapping = {}
    for line in BINDINGS.strip().splitlines():
        method, *names = line.split()
        if method not in calls:
            raise ValueError(f'Missing public xlang operation {method}')
        for suffix in names:
            mapping.setdefault('libusb_' + suffix, []).append(method)
    if not windows:
        for name in WINDOWS_ONLY:
            del mapping[name]
    if mapping.keys() != public:
        raise ValueError(f'Mapping differs from SDK: {sorted(mapping.keys() ^ public)}')
    unsupported = NO_WINDOWS_POLL if windows else set()
    if public - imports - direct != EQUIVALENTS.keys() | unsupported:
        raise ValueError(f'Unexpected uncovered operations: {sorted(public - imports - direct)}')
    for name, (replacement, marker) in EQUIVALENTS.items():
        if replacement not in imports or marker not in source:
            raise ValueError(f'Missing implementation for {name}')
    return {
        'platform': platform, 'version': data['version'], 'sdk': version,
        'manifestSha256': sha256(manifest), 'headerSha256': sha256(header),
        'runtimeSha256': sha256(sdk), 'bridgeSha256': sha256(bridge),
        'sources': {file.relative_to(package).as_posix(): sha256(file) for file in sources},
        'functions': len(functions), 'inline': sorted(inline), 'aliases': aliases,
        'direct': sorted(direct), 'imports': sorted(imports), 'unsupported': sorted(unsupported),
        'equivalents': {key: value for key, (value, _) in EQUIVALENTS.items()},
        'mapping': dict(sorted(mapping.items())),
    }


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--receipt', type=Path, required=True)
    args = parser.parse_args()
    result = verify(args.package_root)
    args.receipt.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8', newline='\n')
    print(f'{result["platform"]}: {result["functions"]} exports, {len(result["inline"])} inline helpers, '
          f'{len(result["aliases"])} alias, {len(result["unsupported"])} unsupported')
