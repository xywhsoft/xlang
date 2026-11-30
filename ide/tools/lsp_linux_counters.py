"""Linux process residency and available memory for LSP acceptance checks."""

from pathlib import Path
import time


class LinuxCounters:
    @staticmethod
    def memory(client):
        proc = Path('/proc') / str(client.process.pid)
        status = LinuxCounters.kib_fields(proc / 'status', ('VmRSS', 'VmHWM'))
        pages = LinuxCounters.kib_fields(proc / 'smaps_rollup', ('Private_Clean', 'Private_Dirty'))
        return dict(workingSet=status['VmRSS'], peakWorkingSet=status['VmHWM'],
                    privateResident=pages['Private_Clean'] + pages['Private_Dirty'])

    @staticmethod
    def qualify(rows, minimum, **details):
        available = LinuxCounters.kib_fields(Path('/proc/meminfo'), ('MemAvailable',))['MemAvailable']
        rows.append(dict(time=time.time(), requiredGiB=minimum, availablePhysical=available, **details))
        if available < minimum * 1024**3:
            raise RuntimeError(f'Available Linux memory fell below {minimum:g} GiB: {details}')

    @staticmethod
    def kib_fields(path, names):
        values = {}
        for line in path.read_text(encoding='utf8').splitlines():
            name, _, value = line.partition(':')
            if name in names:
                kib, units = value.split()
                if units != 'kB':
                    raise ValueError(f'Unexpected unit for {name} in {path}: {units}')
                values[name] = int(kib) * 1024
        return values
