# Native static link requirements

A source package can opt into section-based native linking without changing
the language declarations or adding per-method wrappers:

```json
"artifact": {
  "nativeLink": {
    "functionSections": true,
    "dataSections": true,
    "gcSections": true,
    "printGcSections": false
  }
}
```

All four properties are exact JSON booleans. Unknown properties and other value
types are rejected. Printing discarded sections requires `gcSections: true` in
the same manifest. Omitting this object preserves the original link behavior.
Requirements are enable-only and combined across imported packages: `false`
does not revoke another package's requirement.

The compiler applies the selected options before compiling generated/native C.
The C environment report records both the option operations and the merged
`nativeLink` object. A provider that rejects a required option fails compilation;
it does not silently emit an untrimmed product. Required features are checked
through the optional `tcc_native_link_features()` provider query; an old
provider remains usable for ordinary packages but is rejected for requirements
it cannot certify. This also covers providers that silently ignore unknown
`-f` options. The selected compilation defines `XL6_NATIVE_LINK_SCHEMA=1` so a
static SDK can reject an older compiler that ignores the new manifest field.

Use existing `links` for real static archives or explicit object inputs and leave
`loadlibs` empty for those static inputs. `links` does not imply that every
archive member is needed. The actual linker uses undefined symbols to select
archive members and their relocations to retain dependent functions/data.
`cSourceGroups` continues to select optional source compilation units using
verified XLIR reachability. Its `requiredSymbols` still denotes resident
runtime requirements, not a manually maintained native C call graph.

Trimming retains callbacks, referenced function-pointer tables, constructors,
destructors, exports and necessary unwind metadata. A public provider table that
references all operations legitimately keeps those operations. Smaller provider
configurations need explicit native feature contracts; a linker cannot infer
that runtime input will never request a supported operation.

A static engine must use the program's one compatible XRT implementation.
Its public declarations, feature configuration, object ABI and ownership
contracts remain one matched set. A DLL import library is not a static archive
of the engine implementation. Object format compatibility and section garbage
collection are independently verified capabilities.

For language JIT modules, the host's named module ABI and the verified language
exports form explicit roots before relocation. Host lookup and root collection
share `src/api/xl_module_native_abi.inc`; optional ABI functions are selected
only when defined in the actual compiled symbol table. An arbitrary C JIT
module retains TinyCC's conservative public-symbol behavior unless its caller
explicitly supplies link roots. Code not exported or reachable is not promised
to remain available through ad hoc raw-symbol lookup in an opt-in trimmed
language module.

## Selecting GC for a final build

`xl build app.xl --gc-sections -o app.exe` enables function and data sections
for C compiled by xlang and section GC for the final link. The same flag works
with C entries and shared outputs. An `.xlp` can set the top-level boolean
`"gcSections": true`. The CLI flag also enables GC when that field is omitted
or false. Either setting is combined with the imported packages' requirements.

Compile GCC input objects with `-ffunction-sections -fdata-sections` before
linking or adding them to an archive. The final link can discard unused
independent sections from explicit objects and selected archive members.
Entrypoints, reachable relocations, exported interfaces, and initialization
records retain their normal linker rules.

## Building an xlang static library

`xl build producer.xl --static -o native/libproducer.a --emit-header native/producer.h`
builds a relocatable archive exposing the producer's explicit C ABI exports.
Functions and data use separate sections by default, including code from
positional C helpers. The final consumer controls GC. A request to apply GC
while producing the archive reports a final-link requirement.
The optional header describes that ABI. The package supplies xlang `export
extern` declarations in `artifact.xlSources` and lists its archive and any
required GCC objects or archives in `links`. Consumers use the ordinary package
import. Put a provider archive after the input that references it.

The archive contains the xlang fragment and any positional C helper sources.
The xlang fragment must be stateless and expose at least one explicit C ABI
function export. Executable entry points, xlang global storage and host-managed
module lifetimes are rejected. The final executable or JIT link resolves
native references with a compatible target and C ABI. Windows members use
TCC's relocatable ELF representation with the Windows calling convention. The
final TCC link consumes them alongside native AMD64 COFF inputs.

Set `artifact.runtimeSymbols` to the resident runtime requirements of the
archive. The checked C exports in the scalar fixture use
`["xl6CodeLeaseAcquireScoped", "xl6ForeignCallBegin"]`. Declare additional
resident symbols and `artifact.xrtModules` for the producer's XRT dependencies.
The final link selects one implementation of those components. The package
interface describes the exported C ABI. Ordinary xlang type and generic
interfaces still require xlang declarations or a separately registered
compiled host package.

`python tools/check_xlang_static_archive.py --xl <candidate-xl> --out <fresh-dir>`
checks package import, mixed GCC objects and archives, JIT and AOT execution,
and diagnostics for unsupported archive inputs.

An indexed archive member must supply the symbol advertised by the archive
index. Pure GCC LTO inputs need native code produced with `-fno-lto`. A fat
object can supply its existing native code. Use `ar rcs` for self-contained
archives, including when replacing thin archives.
