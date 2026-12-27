"""Contract for simulated USB INQUIRY, separate from QEMU and the no-device guard."""


INQUIRY_SOURCE = 'examples/storage_inquiry.xl'

# Scenario, last operation before releasing the context, expected xlang error.
# The first row exercises the unmodified success path of the QEMU example.
INQUIRY_SCENARIOS = {
    'ok': ('status', None),
    'vendor': ('scan', 'Expected a QEMU disk'),
    'protocol': ('scan', 'Expected SCSI Bulk-Only Transport'),
    'endpoint': ('scan', 'Bulk endpoints missing'),
    'serial': ('serial', 'Wrong disk'),
    'bound': ('serial', 'Expected an unbound device'),
    'short-command': ('command', 'INQUIRY command failed'),
    'submit': ('submit', 'Cannot submit INQUIRY read'),
    'short-data': ('data', 'Invalid INQUIRY response'),
    'timeout': ('data', 'Invalid INQUIRY response'),
    'tag': ('status', 'Device rejected INQUIRY'),
    'residue': ('status', 'Device rejected INQUIRY'),
    'status': ('status', 'Device rejected INQUIRY'),
    'short-status': ('status', 'Device rejected INQUIRY'),
}


def verify_inquiry(record, source_sha256):
    expected = {name: dict(releasedAfter=phase, error=error)
                for name, (phase, error) in INQUIRY_SCENARIOS.items()}
    if (not isinstance(record, dict) or record.get('case') != INQUIRY_SOURCE or
            record.get('scope') != 'simulated-usb' or not source_sha256 or
            record.get('sha256') != source_sha256 or
            not all(record.get(mode) is True for mode in ('check', 'jit', 'aot')) or
            record.get('scenarios') != expected):
        raise ValueError('Incomplete simulated USB storage inquiry evidence')
