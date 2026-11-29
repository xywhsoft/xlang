"""Derive the private XRT implementation used by the Windows language server."""
import hashlib
from pathlib import Path


SPAN_FUNCTION = 'eb967c1c5013927e73cfc41c5f60274e74621c53de6bc998e412ed666612654c'


def derive(source: Path, output: Path) -> dict | None:
    raw = source.read_bytes()
    text = raw.decode('utf-8').replace('\r\n', '\n')
    signature = 'static xrt_heap_free* __xrtHeapAllocSpan(uint16 iClass)\n'
    if text.count(signature) != 1:
        return None
    start = text.index(signature)
    end = text.index('\n}', start) + 2
    while end < len(text) and text[end] == '\n':
        end += 1
    function = text[start:end]
    if hashlib.sha256(function.encode()).hexdigest() != SPAN_FUNCTION:
        return None

    sizes = '\tif ( iBlockCount < XRT_HEAP_SPAN_MIN_BLOCKS ) {'
    allocation = '\tpAllocation = __xrtBackingAlloc(iBytes + (XRT_HEAP_ALIGNMENT - 1u));'
    assert function.count(sizes) == function.count(allocation) == 1
    function = function.replace(sizes, '''#if defined(XLS_RUNTIME_WIN64_SPAN_BACKING)
	if (spanVmEnabled) iBlockCount = spanVmBlockCount(iSpanHeader, iStride);
#endif
''' + sizes)
    function = function.replace(allocation, '''#if defined(XLS_RUNTIME_WIN64_SPAN_BACKING)
	if (spanVmEnabled) pAllocation = spanVmAllocate(iBytes);
	else
#endif
''' + allocation)
    alignment = '\tif ( (uintptr_t)pAllocation > (UINTPTR_MAX - (XRT_HEAP_ALIGNMENT - 1u)) ) {'
    assert function.count(alignment) == 1
    function = function.replace(alignment, '''#if defined(XLS_RUNTIME_WIN64_SPAN_BACKING)
	/* System page slots already satisfy XRT's alignment. */
	if (!spanVmEnabled)
#endif
''' + alignment)
    guard = '''#if defined(_WIN64) && (defined(__x86_64__) || defined(_M_X64)) && !defined(XRT_FEATURE_MEMORY_DEBUG)
#define XLS_RUNTIME_WIN64_SPAN_BACKING 1
#include "analysis/runtime_span_win64.inc"
#endif

'''
    contents = text[:start] + guard + function + text[end:]
    if b'\r\n' in raw:
        contents = contents.replace('\n', '\r\n')
    generated = contents.encode('utf-8')
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open('xb') as target:
        target.write(generated)
    producer = Path(__file__).resolve()
    return dict(source=str(source), sourceSha256=hashlib.sha256(raw).hexdigest(),
                compiledSource=str(output), compiledSha256=hashlib.sha256(generated).hexdigest(),
                sourceMaterials={str(producer): hashlib.sha256(producer.read_bytes()).hexdigest()})
