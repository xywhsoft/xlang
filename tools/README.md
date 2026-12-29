# tools

This directory contains DEMO6 toolchain setup scripts and engineering guard checks.

`check_compiled_packages.ps1 -RuntimeDirectory <fresh-release> -Directory <fresh-evidence>`
checks resident per-package embedding against both actual DLLs and source-free
EXEs. Add `-PublicDirectory <verified-source-cohort>` for interface/IR fault and
strict C checks. `build_xlir_public_source_driver.ps1 -RuntimeResource <fresh-runtime-resource.c>`
pins/stages the same build's nested runtime VFS without borrowing a default old
resource. See [Compiled Host Packages](../docs/compiled-host-packages.md).

`check_network_public_shipping.py --manifest tools/tls_surface_public_fixtures.json`
selects 47 ordinary TLS positives and four semantic negatives; the separate
`tools/tls_negotiation_public_fixtures.json` exercises twelve restricted policies.
Fixtures own their peers; old generated templates requiring a provisioning driver
must not be run as self-contained cases. See [TLS product scope and remaining callbacks](../docs/tls-surface-closure-2026-10-26.md).

`check_network_public_shipping.py --manifest tools/network_surface_public_fixtures.json`
selects 43 normal network positives and four compile negatives, including actual
explicit backend switching and owned unique-path NetFile I/O. Role inventory
checks read this manifest by default. See [network module roles and product scope](../docs/network-surface-closure-2026-10-26.md).

`check_tls_verified_peer_packet.py --products <ordinary-release> --build-report <build.shipping.json> --out <fresh-directory>`
tests the private post-verification snapshot against real baseline libraries.
The new packet and unchanged private TLS diagnostic helper are the compiled
subject; this does not claim public callbacks, CRL, or rebuilt-product acceptance.
See [the real verifier gap and owned preparation](../docs/tls-verification-callback-gap-2026-10-26.md).

`check_network_public_shipping.py --manifest tools/x509_public_fixtures.json`
selects 40 offline valid-material positives and four private-field compile negatives
(245 product stages per OS). `tools/x509_policy_public_fixtures.json` adds seven
targeted policy-value stages without repeating the unchanged batch. The inventory
checker reads both X.509 manifests by default. See [X.509 public closure](../docs/x509-public-closure-2026-10-26.md).

`check_network_public_shipping.py --manifest tools/crypto_surface_public_fixtures.json`
selects 27 ordinary crypto/key-format positives and three compile-time negatives
(166 product stages per OS), including actual calls of all 74 key-format ABIs.
The role-inventory checker reads both concurrency and crypto-surface manifests by
default; `--fixtures` can explicitly provide a list. Inventory validity is not
runtime acceptance. See [crypto public surface](../docs/crypto-public-surface-2026-10-26.md).

`check_network_public_shipping.py --manifest tools/concurrency_public_fixtures.json`
selects 24 concurrent positives and eight compile-time negatives (153 ordinary
product stages per OS). `check_five_groups_module_roles.py --self-test` separately
lints the fixed 198-module role inventory; it does not establish runtime coverage.
See [concurrency product regression](../docs/concurrency-public-closure-2026-10-26.md).

`check_network_public_shipping.py --manifest tools/crypto_public_fixtures.json`
selects five ordinary crypto positives and two compile-time negatives (33 stages
per OS) on rebuilt source-free products; the default network batch is unchanged.
`check_xrt_external_api_matrix.py --out <fresh-report.json>` separately checks
exact external declarations/providers/consumers without executing external APIs.
See [crypto product migration](../docs/crypto-public-migration-2026-10-26.md) and
[external API ownership](../docs/build-external-api-ownership.md).

`check_stdlib_crypto_chacha20_source.py --root <frozen-root> --public <complete-cohort> --out <fresh-directory>`
checks the resident raw primitive on a complete source cohort: ordinary fixed
vectors, exact byte input, JIT/module/standalone AOT, strict C, closed IR and
pruning. This is not shipping or security acceptance; see
[the advanced ChaCha20 contract](../docs/crypto-chacha20-advanced.md).

`build_xlir_validation_driver.ps1 [-PublicDirectory <current-complete-cohort>]`
uses one verified full-source archive for batch and single contracts; without a
cohort it builds the ordinary source driver first. No partial frontend source list
or provider substitution. `run_xlir_parameterized_guards.ps1` reuses its cohort and
binds the three reviewed C-owned workers explicitly; 74 inventory entries are not
a claim that all scenarios passed. See [contract cohort validation](../docs/contract-cohort-2026-10-26.md).

`check_network_public_shipping.py --manifest tools/tls_public_fixtures.json`
uses the same ordinary-product gate for 10 TLS positives and two compile-time
negatives (63 stages/OS). Explicit `.xl` support files retain relative imports;
the default 18-case network batch remains 99 stages. Fixed valid material and
self-owned literal loopback only. See [TLS close lifetime](../docs/tls-close-lifetime-2026-10-26.md).

`build_xlir_public_source_driver.ps1` stages compiler sources through the existing
contained-relative-path helper, including Windows PowerShell 5. Its real 2,268-file
mapping, byte equivalence and full current-source build are recorded in
[source staging validation](../docs/source-driver-staging-2026-10-26.md).

`check_network_public_shipping.py --root <ordinary-frozen-build> --build-report
<build.shipping.json> --out <fresh-directory> [--jobs 2]` runs the 18-case
`network_public_fixtures.json` batch on actual CLI/compiler/runtime products:
99 stages per OS, compile-once API IR/C/header/JIT/module/AOT/checked retirement,
strict O0/O2 and relocated standalone output. Only numeric/self-owned loopback
and local metadata; no public DNS/security tests or source-object replacement.
`check_core_guard_language_source.py --manifest <cases.json>` accepts the same
explicit case schema; without it the original 30-positive/4-negative core batch
is unchanged. Source-cohort results are not ordinary product acceptance.
See [network migration and close contract](../docs/network-public-migration-2026-10-26.md).

`check_stdlib_crypto_asn1.py --root <fresh-demo6> --out <fresh-directory>` checks
the first resident crypto/ASN.1/PEM subset against actual DLL/SO products:
JIT, module relocation, standalone executables, GCC O0/O2, rejected ABI contracts,
native allocation prefixes and SHA256-only pruning. `--group crypto` omits ASN.1.
This is not full concurrency, asymmetric crypto, X.509, TLS or RC0 acceptance.

`check_stdlib_windows_nls_sdk_shipping.py --root <frozen-demo6> --build-report
<ordinary-build.json> --out <fresh-directory>` is the Windows-only mandatory
`windows-nls-sdk` gate. Actual DLL/TCC/VFS consumers check strict UTF-16, NUL,
surrogate and capacity rules; compiler output is relocated without xl imports.
GCC O0/O2 applies to the public API hosts, not to the TCC consumer. Six controls
and an explicit old-product missing-flag lane are separate from full53 acceptance.

`check_stdlib_dll_response_helper.py --root <demo6> --out <fresh-directory>` tests
the Windows response helper with an isolated native protocol probe, space paths,
exact UTF-8 bytes, stderr, exit 29, launch failure and unresolved variables. It
does not compile a DLL. `check_stdlib_symbol_table_line_endings.py` checks LF/CRLF
acceptance and renamed/duplicate/lone-CR rejection without relaxing snapshot
header hashes. Both are build prerequisites, not runtime or full53 acceptance.

`check_stdlib_signal_language_oom_shipping.py --root <frozen-demo6> --build-report
<ordinary-build.json> --out <fresh-directory> --jobs 2` is the required
`signal-language-oom` gate. All eight original signal fixtures use unchanged
actual-product emitted C and runtime/compiler DLL/SO at O0/O2. Complete
caller-thread prefixes and full heap ledgers are mandatory. Transparent
`xl6ForeignCallbackFail` / `xrtValueInvoke` observation proves the two optional
diagnostic allocation fallbacks preserve the original exception; all other OOM
must escape as MemoryError. Nine compiled leak/debug/injection/witness/provider
controls must fail. No ChannelError waiver, runtime implementation objects,
unobserved JIT OOM, trimmed AOT OOM or full53 claim.

`check_stdlib_system_suites_shipping.py --root <frozen-demo6> --build-report
<ordinary-build.json> --out <fresh-directory> --jobs 2` is the required
`native-system` gate. Four original time/environment suites and a real-entry
signal consumer run on runtime/compiler DLL/SO at O0/O2. No private signal hooks,
recorder injection or implementation objects. Full heap ledgers, original
logical prefixes, additional signal confirmations and warm process-resource
baselines remain distinct. Seven compiled leak/debug/injection/provider controls
must be rejected, including strong/weak/data definitions and COFF weak aliases.
POSIX process-local DST cases never substitute Windows system-zone acceptance;
language OOM, source white-box races, OS join and full53 remain separate.

`check_stdlib_text_suites_shipping.py --root <frozen-demo6> --build-report
<ordinary-build.json> --out <fresh-directory> --jobs 2` is the required
`native-text` product gate. Fourteen unchanged native test hosts link actual
runtime/compiler DLL/SO at O0/O2. Consumer reset observation checks full heap
ledgers before and after old counters reset. Persistent physical-allocator
prefixes, original one-shot logical regex/pattern prefixes and single-point
failures stay separate. Eleven compiled leak/debug/injection/provider controls
must be rejected. This is not generated-language OOM, runtime sanitizer,
worker-wide injection, OS join, image-unload or full53 acceptance.

`check_stdlib_resource_identity_shipping.py --root <frozen-demo6> --build-report
<ordinary-build.json> --out <fresh-directory>` is the required `resource-identity`
gate. Three resource families use real managed creators and runtime/compiler
DLL/SO consumers at O0/O2. Native TLS exit witnesses allow allocation metadata
checks after XRT entry return, without retired-pointer reads or forced OS-ID
reuse. Full constructor OOM prefixes, wrong-owner guards, remote destruction and
heap ledgers must pass. Optional paired `--baseline-root`/`--baseline-build-report`
require twelve genuine-old-product missing-pin rejections. This is managed
identity retention, not arbitrary host-thread reuse safety, OS join or unload.

`check_stdlib_process_language_oom_shipping.py --root <frozen-demo6> --build-report
<ordinary-build.json> --out <fresh-directory> --jobs 2` preserves all eleven
historical language Process fault fixtures. Actual CLI output is compiled
unmodified at O0/O2 and linked against each genuine runtime/compiler DLL/SO.
Transparent consumer call-site probes forward real Spawn/outcome calls and keep
private waiter references through managed boxing failures. Complete caller-thread
prefixes require MemoryError, except one exact optional cancellation diagnostic
fallback in its designated fixture. Seven compiled controls include missing
injection, leaked references, missing cancellation observation and a fake provider
definition, with CRLF verification. This required `process-language-oom` gate is
observed emitted-C execution, not unobserved JIT/trimmed AOT/provider unloading.

`check_stdlib_process_source_contracts.py --root <selected-demo6> --out <fresh-directory>`
is a white-box source gate, not a shipping substitute. Live/File/Future units use
actual undefined symbols and the canonical component dependencies for linkage.
One full native/error object per optimization level is shared by all hosts;
private mapper calls use a real V4 capture frame. Old-arity compilation and
NULL-frame execution controls must fail in their designated stages. Default
levels are O0/O2; Linux `--sanitize` retains the O1 ASan/UBSan lane. Optional
`--family future` remains an explicit subset. The existing process source scripts
delegate their three corresponding unit steps to this runner.

`check_stdlib_process_oom_shipping.py --root <frozen-demo6> --build-report
<ordinary-build.json> --out <fresh-directory>` is the required `process-oom`
product gate. Five native test families link the actual runtime/compiler DLL/SO
at O0/O2, with complete caller-thread allocation prefixes and real heap ledgers.
Snapshot-derived observation layout permits a retained private waiter join;
no runtime implementation/provider is compiled into the hosts. Four compiled
no-injection/leaked-stage controls must fail assertions. Source-only private
mapper/POSIX-plan units, language OOM migration and platform conditions remain
separate; no worker-wide OOM, image-unload or full53 claim.

`check_stdlib_strict_c_shipping.py --root <frozen-demo6> --build-report
<ordinary-build.json> --aot-report <complete-aot-results.json> --out <fresh-directory>`
generates C with the actual CLI for the complete AOT assertion population, then
compiles each positive fixture at O0/O2 with C11/Wall/Wextra/Werror and the existing
explicit generated-code warning exceptions. Its inspection SDK uses the same
build's public headers and private VFS inputs, without source/provider fallback.
Six real malformed-C controls must be rejected. Hosted/platform execution
conditions remain visible; compilation is not execution or full53 acceptance.

`check_stdlib53_pruning_shipping.py --root <frozen-demo6> --build-report
<ordinary-build.json> --inventory-report <complete-products.json> --aot-report
<complete-aot.json> --out <fresh-directory>` runs after the product/AOT receipts.
Its independent `stdlib53_pruning_contract.py` maps exactly all 53 module roles
to 48 actual-product configurations, including typed equivalents/internal roles.
Saved native inputs compile at O0/O2; actual features/symbols and Linux genuine-SO
resident plans distinguish required dependencies from unrelated families. Five
compiled retained-code controls and a missing-implementation control must fail
the same predicate. Inspection objects never replace the real product runtime;
this is not function-level or stripped-executable symbol minimality/full53 proof.

`check_stdlib_process_open_shipping.py --root <frozen-demo6> --build-report
<ordinary-build.json> --out <fresh-directory>` is a required product gate.
It uses real Windows ShellExecute or Linux XRT spawn/PATH lookup, with a headless
controlled application/external launcher and exact Unicode/space/metacharacter
target checks. Each actual JIT/module/relocated-AOT lane requires its own arrival
marker; application exit 7 must not become the API's boolean result. No registry
changes, desktop application, XRT/provider substitution or arbitrary association
acceptance is claimed. Generated C also compiles strictly at O0/O2.
`check_stdlib_guide_contracts.py --root <frozen-demo6> --out <fresh-directory>`
is the companion required documentation gate. It compares the current guide
example with `stdlib_containers_guide.xl` and refuses six stale/wrong variants;
the product/AOT inventories execute the example separately.

`check_stdlib_product_witnesses.py --census-report <actual-SO-census.json>
--windows-products <aggregate.json> --windows-aot <aot.json> --linux-products
<aggregate.json> --linux-aot <aot.json> --out <new-report.json>` is a read-only
WSL audit associating each public signature with the same passing source case
in genuine Windows/Linux JIT/module and relocated AOT reports. It rehashes
transitive inputs, products, children, objects, logs and AOT images. Hosted or
platform requirements, unexecuted functions, differing sources/products and
missing execution modes cannot substitute for a witness. This is not runtime
branch instrumentation or full53 acceptance. Run its 16 positive/refusal
controls with `python3 tools/test_stdlib_product_witnesses.py` inside Linux.
See [Signature/product witnesses](../docs/stdlib53-b337-product-witnesses.md).

`check_stdlib_native_defaults.py --root <frozen-demo6> --build-report
<ordinary-build.json> --out <fresh-output>` checks required queue capacities,
SlotMap local/global/field defaults and Array range removal through genuine
source-free JIT/module/relocated-AOT products and saved strict O0/O2 C. It also
checks nonnullable queue declaration initialization, nullable deferred creation,
character OrderedMap keys, character-descriptor pruning, ten semantic negatives
and Linux SO IR/C/header mutation controls. It is a required product gate.
`check_stdlib_intrinsic_coverage.py` takes the same arguments on Linux and checks
registered signatures/classes plus 142 native container member/arity/property
contracts against exact source-to-Typed-IR observations. Shadow/declaration/comment,
unreachable and legacy-observer controls prevent false bindings; dependent generic
templates are not executable ABIs. This required Linux product gate is binding
coverage, not runtime branch coverage. Static and class signatures must also
have a call in a reachable lowered function; the report preserves source
positions and separate reachable fixture lists for all three categories.
See [Native container contracts](../docs/stdlib53-b332-native-public-surface.md).

`check_stdlib_retired_text_bridges.py --root <frozen-demo6> --build-report
<shipping.json> --out <fresh-directory>` is the required retired-text gate.
Each retired internal namespace call must fail before C output; explicit raw
externs cannot acquire a compiler-generated implementation. Public resident
text, exact NUL/Unicode/size and function values run in real JIT/module/relocated
AOT and strict O0/O2 C. Linux also checks genuine-SO closed bridge kinds/plans.
Optional `--baseline-build-report <old-shipping.json>` requires all 26 old
implementations to be reachable in that immutable old product. The aggregate's
`--retired-text-baseline-build-report` pins and forwards this requirement, even
when a failed/stale child must be rerun; reuse cannot silently waive it.

`check_stdlib_queue_product_stress.py --root <frozen-demo6> --build-report
<shipping.json> --out <fresh-directory>` is the required actual-library queue
stress gate. Runtime/compiler libraries, O0/O2 observers, exact single/batch
transport, role barriers/FIFO, WaitQueue MPMC and actor-local allocator prefixes
are tested without replacement providers or linker copy interposition. Four
source-free JIT/module/relocated-AOT programs and Linux genuine-SO family plans
complete the gate; scheduler-wide simultaneous OOM is not claimed.

Product, AOT and native binding inventories accept explicit
`--additional-fixture-source <new-stdlib-family.xl>` assertions. Unlike replacement
`--fixture-source`, this grows both the recorded candidate count and selected
population, preserving the frozen count separately. Existing/duplicate names,
missing files, non-language inputs and out-of-scope family names are refused.
Native census reuse must match both replacement and addition lists exactly.
`test/cases/stdlib_fixture_inputs_controls.py --root <frozen-demo6> --out
<fresh-report.json>` checks ten positive/refusal controls for this boundary.

`check_stdlib_tree_keys_shipping.py --root <frozen-demo6> --build-report
<shipping.json> --out <fresh-directory>` is the required native ordered-key gate.
It exercises all twenty C ABI scalar profiles and exact immutable bytes keys
through actual JIT/module/relocated AOT products, strict O0/O2 generated C and
real provider objects. Linux additionally checks actual-SO IR/C/header refusal,
artifact-plan byte-codec selection, physical key ownership and complete native
allocation-fault prefixes. No source compiler objects or replacement providers
are accepted; a stripped TCC symbol table is not pruning evidence.

`check_stdlib_current_products.py --reuse-child-report tree-keys=<results.json>`
can reuse this independently completed expensive gate. Reuse requires matching
runner, build report and all three actual products, followed by rehashing every
recorded input, product, object and log. Stale or failed reports run fresh, and
the aggregate always records whether a child was reused and revalidated.

`check_stdlib_current_products.py --reuse-report <prior-aggregate>` always reruns
the complete fixture inventory. A completed child is reused only for identical
build/products after rehashing its recorded inputs, products and logs. Failed or
changed children run in fresh directories; reused children are explicitly marked.
The product aggregate, AOT inventory and intrinsic census accept repeatable
`--fixture-source <existing-name.xl>` updates to assertion sources. Unknown or
duplicate names are refused; inventory size and immutable product inputs are
unchanged. Updated sources are hashed, and census cache reuse must match the
explicit update list as well as all recorded inputs.
Terminal assertions use the private child's native size/input/tty exit checks,
not contiguous size/reply text in a ConPTY VT redraw stream. Missing/wrong resize
controls must still fail; this does not add retries or change the system backend.

`check_stdlib_internal_container_closure.py --root <frozen-demo6> --build-report
<ordinary-build.json> --out <fresh-output>` runs six source-free real-product
JIT/module/relocated-AOT paths and strictly compiles saved production native
inputs and generated C at O0/O2. Feature/object-symbol checks distinguish
PtrArray/IntMap/AVL dependencies from excluded raw stack families; three actual
retained-code objects must be rejected. Inspection objects are rebuilt, not used
as runtime substitutes. This is not a complete stripped-AOT symbol table or
full53/function-coverage proof. See [Internal container closure](../docs/stdlib53-b331-internal-container-closure.md).

`check_stdlib_worker_completion_shipping.py --root <frozen-demo6> --build-report
<ordinary-build.json> --out <fresh-output>` runs the full task-worker population
using C/IR from the genuine CLI and both resident DLL/SO products at O0/O2.
It retains 3978 executions, 90 result-allocation faults, 972 discarded Futures,
five complete worker-TLS allocation prefixes and callback/allocator rejection
controls. No compiler objects or native providers are rebuilt. Generated-C
allocation entry is observed; the product runtime remains unmodified. Logical
module completion is not OS join, scheduler-wide OOM or module-unmap proof.
`check_stdlib_current_products.py` requires this gate and the exact native
Future payload-policy gate. See [Task-worker quiescence](../docs/stdlib53-b330-task-worker-quiescence.md).

`check_stdlib_channel_recipes.py --root <frozen-demo6> --public-directory
<fresh-source-build> --out <fresh-output>` verifies the closed Channel source
schema and owned receive IR plan, dependent logical contracts, actual lowering,
ownership and checked outcomes, rejected mutations, actual Cgen schema factories
and private native result slots at O0/O2, plus legacy regressions.
This is a prerequisite, not public recv/WaitQueue or shipping acceptance.
See [Channel owned receive IR contract](../docs/stdlib53-b220-channel-ir.md).
See [Typed and lowered receive integration](../docs/stdlib53-b221-channel-receive-ir.md).

`check_stdlib_tree_owned_queries.py --root <frozen-demo6> --public-directory
<fresh-source-build> --out <fresh-output>` verifies the twelve owned OrderedMap
queries, exact nullable presence, generic keys/values, retired Into rejection,
real IR mutations, JIT/module/AOT, complete allocation and unreported-failure
prefixes and O0/O2 lifetimes in resident and independently linked artifact-plan
programs. Linux `--sanitize` instruments the selected closure and generated host,
not the entire compiler/runtime. This is not shipping DLL/VFS or full53 acceptance.
See [Owned Tree queries](../docs/stdlib53-b218-tree-owned-queries.md).

`check_stdlib_tree_query.py --root <frozen-demo6> --public-directory
<fresh-source-build> --out <fresh-output>` compiles the actual new native Tree
query body at O0/O2 and verifies private result slots, exact absence, nullable
values, independent ownership and complete allocation-failure prefixes. It
executes four compiled bad-provider controls, partial owning copy failures,
native and adjacent language/IR regressions and 1000 lifetimes per optimization in both
resident and independently linked artifact-plan closures. Linux `--sanitize`
instruments the selected native closure and host, not the entire source compiler.
This is not the language Into-to-multi-return cutover, Future/owning-record
domains, shipping DLL/VFS or full53. See
[Native Tree queries](../docs/stdlib53-b217-tree-query-native.md).

`check_stdlib_container_names.py --root <frozen-demo6> --public-directory
<fresh-source-build> --out <fresh-output>` verifies OrderedMap migration and
the exact Queue/MpmcQueue type identity. It batches all 38 affected sources
(including the deliberate non-copyable thread rejection), rejects five bad
source contracts, checks genuine Tree IR mutations, runs JIT, strict O0/O2
independent programs with 1000 lifetimes, Queue-only symbol pruning and real
public module/AOT products. It does not modernize Tree result APIs or certify
concurrent stress, shipping DLL/VFS or full53. See
[Public container names](../docs/stdlib53-b216-container-public-names.md).

`check_stdlib_slot_map.py --root <frozen-demo6> --public-directory <fresh-source-build>
--out <fresh-output>` checks public SlotMap explicit construction and nine core
methods using the fresh source compiler. It verifies direct typed slots/Key,
precise string/bytes, nullable and reference elements, deterministic C/JIT,
strict O0/O2, 1000 lifetimes per optimization, malformed IR refusal and complete
insert/get/size/no-diagnostic/OOM prefixes with successful retry. This is not
public snapshots, paired iteration, frame/cell, persistence, a pruned shipping
artifact or full53 acceptance; see [SlotMap core](../docs/stdlib53-b214-slot-map-core.md).

The same tool with `--snapshots --pruned` adds public independent keys/values,
sealed owning-native-record foreach (including all control-flow cleanup exits),
snapshot-specific checked and complete allocation prefixes, and O0/O2 independent
executables linked only from the actual artifact plan. Value-only symbol checks
exclude key snapshot/boxing/hash/factory providers. It also emits and runs a real
public-API AOT executable. For the unbundled source driver, tracked private-source
VFS entries are expanded into a byte-verified physical SDK under the frozen root;
existing mismatched files are rejected. This does not rebuild shipping VFS blobs,
stage nested compiler-import resources, or certify `import xlang`, DLL/SO,
paired snapshots, frame/cell, persistence or full53. See
[SlotMap language snapshots](../docs/stdlib53-b215-slot-map-snapshot-language.md).

`check_stdlib_slot_map_snapshot.py --root <frozen-demo6> --out <fresh-output> [--sanitize]`
checks owning SlotMap key/value snapshots, five transfer domains, schema aliases,
source destruction, reentrant/no-diagnostic failures and complete allocation
prefixes. Three compiled bad providers must be rejected. A separately linked
value-only program executes without the optional key projection/hash/factory.
Linux sanitizer covers these selected native closures, not public SlotMap,
VFS or full53 shipping acceptance.

`check_stdlib_native_value_ir.py --fixture stdlib_native_value_bridge.xl`
adds closed owning-record extern contracts, direct native arguments/results,
100 genuine-key public JIT rounds, 1000 strict C lifetimes per optimization and
reported/unreported failure after acquiring a returned owner. Wrong typed IR
contracts must reject before output. This is not public SlotMap completion.
`check_stdlib_native_value_ir.py --fixture stdlib_native_value_collections.xl`
adds typed Array/List/Set/Dict, nested/erased import and mutable Set identity
coverage to the genuine-key host contract. Five compiled mutants include
wrong language identity and an empty-only descriptor assignment. The default
fixture remains the adjacent synchronous record ABI regression.
`check_stdlib_native_value_extract.py --root <frozen-demo6> --out <fresh-output>`
checks the independent extraction closure at O0/O2; Linux `--sanitize` enables
ASan/UBSan for that closure. These are not public SlotMap or pruned shipping
acceptance; see [native value collections](../docs/stdlib53-b211-native-value-collections.md).

`check_stdlib_native_value_ir.py --root <frozen-demo6>
--public-directory <fresh-source-build> --out <fresh-output>` verifies direct
owning native records through actual source, checked copies/projections,
products, Value boxing and Set equality. It checks deterministic C, public JIT,
strict O0/O2, genuine keys after map destruction and pre-output malformed IR
refusal, complete diagnosticless/OOM prefixes and three compiled bad native
implementations. This is synchronous ABI coverage, not full SlotMap, frame/cell/nullable,
pruned shipping or full53 acceptance; see
[native value IR](../docs/stdlib53-b210-native-value-ir.md).

`check_stdlib_restore_open_native.py --root <frozen-demo6> --out <fresh-output>`
checks the resident Open restoration foundation: declared clone isolation, fresh
DynamicFields, atomic slot publication, exact keys, physical policy rejection,
diagnosticless failures and complete allocation prefixes at O0/O2. Three actual
provider mutants must compile before failing the real contracts. Linux
`--sanitize` instruments the selected native closure. This gate does not claim
language Open IR/Cgen cutover, shipping products or full53 acceptance; see
[Open restoration](../docs/stdlib53-b170-open-restore-native.md).

`check_persistence_restore_graph_language.py --root <frozen-demo6>
--public-directory <source-build> --out <fresh-output> --native-cutover --oom`
checks Closed/Open native restore graphs, 22 malformed IR mutations rejected
before output, deterministic C, real JIT and O0/O2 allocation ledgers. The two
OOM fixtures run every prefix through first no-hit in one process, independently
reinitializing/finalizing and checking each ledger. Set/List/Dict barriers remain;
this is not all-language OOM, shipping or full53 acceptance. See
[Open language restoration](../docs/stdlib53-b171-open-restore-language.md).

## Toolchain

`check_stdlib_list_source.py --root <frozen-demo6> --public-directory <fresh-build> --out <fresh-output>`
checks actual native List literals, default values and expected-type imports,
complete sparse keys, alias-preserving native ANY Array/List conversion, pre-output
IR refusal, deterministic C, public JIT and real pruned O0/O2 artifact plans.
Every allocation prefix reinitializes/finalizes the module and checks its ledger.
Linux `--sanitize` instruments the pruned generated program and selected runtime,
not the whole compiler. Closed mixed List/Array recipes are covered; shipping,
other containers and full53 remain separate. See
[List and Array mixed recipes](../docs/stdlib53-b185-list-mixed-recipes.md).

`check_stdlib_list_native.py --root <frozen-demo6> --out <fresh-output> --restore --batch-import-prefixes --batch-erased-prefixes --import-mutants`
checks resident List language inputs separately from compact persistence arrays,
full int64 sparse keys, exact primitive/reference snapshots, mixed-family memo,
snapshot retirement and first checked failure preservation. Batched import
prefixes independently close every allocation ledger. Four real implementation
controls compile before the same vectors reject narrowed keys, lost failure
latching, invented Append diagnostics and disabled native List erasure.
Linux `--sanitize` instruments only the selected native closure.
This is not the List source-factory/cast cutover or shipping/full53 acceptance;
see [List language inputs](../docs/stdlib53-b183-list-language-input.md).

`check_stdlib_list_persistence.py --root <frozen-demo6> --public-directory <fresh-build> --out <fresh-output>`
checks compact native List projection, JSON/XLON text/file restoration, one
native/wire graph memo, 44 pre-output IR mutations and O0/O2 closed failure
prefixes. Both full and restore-only modules execute their actual pruned
artifact plans and JIT; no caller-supplied provider hides a missing dependency.
Linux `--sanitize` covers only selected projection providers.
`sync_xruntime_value_graph.py --xrt-root <supplier> --baseline <reviewed-commit>`
preflights exact baseline graph sections in Core/runtime implementation and
declaration headers. It preserves the API symbol table, Core time ABI and other
module bodies. See [List persistence](../docs/stdlib53-b182-list-persistence-native.md).

`check_stdlib_dynamic_fields_list.py --root <frozen-demo6> --public-directory <fresh-build> --out <fresh-output>`
checks seven internal DynamicFields copy consumers, one native/wire graph memo,
bounded XLIR type closure, leaf-class pruning and declared-clone restoration of
real native List defaults. O0/O2 closed failure prefixes include post-commit
cleanup errors. Linux `--sanitize` covers selected native providers only.
`check_persistence_restore_graph_language.py --contract-source <contract.c>`
permits a hashed test-only contract override without replacing production source.
`sync_xruntime_dynamic_fields.py --xrt-root <supplier> --baseline <reviewed-commit>`
updates only the two exact-baseline DynamicFields module sections; it does not
migrate Core's time ABI. See [DynamicFields copy and restore isolation](../docs/stdlib53-b181-dynamic-fields-list-copy.md).

`check_stdlib_value_copy.py --root <frozen-demo6> --public-directory <fresh-build> --out <fresh-output>`
checks open copy and native List recursive clone, one mixed graph memo,
20 pre-output IR mutations, O0/O2 failure prefixes, real JIT and continuation
execution. Pruned native inputs use the actual module plan plus an explicitly
reported caller string projection provider. `--test-root` selects only hashed
test inputs. Linux `--sanitize` covers selected native providers, not the whole
compiler. Factories, casts, persistence and full53 shipping remain pending; see
[Open copy and List clone](../docs/stdlib53-b180-open-copy-list-clone.md).

`check_stdlib_list_algebra.py --root <frozen-demo6> --public-directory <fresh-build> --out <fresh-output>`
checks known List shallow copy, right-biased merge, without and compound
assignment using resident native providers. O0/O2 genuine native language
inputs, exact text/nullable domains, checked allocation/provider failures,
82 closed prefixes, 16 pre-output IR mutations, three compiled provider
mutants, deterministic C/JIT, async/generator and declared artifact closures
are checked. Linux `--sanitize` covers only the selected native closure;
`--test-root` records explicit hashed test inputs, never provider overrides.
Source factories, open-var/deep copy, casts/restore and shipping/full53 remain.
See [List shallow copy and algebra](../docs/stdlib53-b179-list-copy-algebra.md).

`check_stdlib_list_static_index.py --root <frozen-demo6> --public-directory <fresh-build> --out <fresh-output>`
checks all nine static List index operations, 50 pre-output malformed IR
rejections, direct scalar/string native reads, owned char/bytes/nullable
projections, consuming writes, compound assignment and `?=`. O0/O2 real native
language inputs, diagnosticless failures, closed allocation/provider prefixes,
three compiled resident mutants and independently linked artifact closures
are checked with ownership ledgers. Linux `--sanitize` instruments only the
selected native closure; `--test-root` is an explicit hashed test-only input.
Source factories, casts/clone/algebra/restore and shipping/full53 remain pending.
See [List static indexing](../docs/stdlib53-b178-list-static-index.md).

`check_stdlib_list_index.py --root <frozen-demo6> --public-directory <fresh-build> --out <fresh-output>`
checks real native List input to generated open index/contains functions, full
signed keys, exact text and scalar/bytes domains, checked failures, retirement
reentry, O0/O2 closed prefixes and three separately compiled provider mutants.
Array and Dict/Set query plans are compiled and run with only their declared
native/resident closure. Each real native TU is built once per optimization;
mutants replace only their actual provider object. Linux `--sanitize` covers
the selected native closure, not the full compiler. `--test-root` and
`--array-fixture` are explicit hashed test-only inputs. Source factories,
static List indices, casts/algebra/restore and shipping/full53 remain pending.
See [List dynamic indexing](../docs/stdlib53-b177-list-index-consumers.md).

`check_stdlib_owned_index_regression.py` takes the same required parameters and
checks existing owned Array/open reads, pre-output IR rejection, native char
projection and continuations using the actual fresh compiler objects on both
platforms. Module allocation prefixes run in one process with independent
initialization/finalization and ledgers at every point.

`check_stdlib_list_refined.py --root <frozen-demo6> --public-directory <fresh-build> --out <fresh-output>`
checks refined Array/List/Dict key contracts, exact signed/NUL keys, actual native
List inputs to generated var methods, O0/O2 ledgers and closed OOM/diagnosticless
prefixes. Same-physical-family IR forgeries and a compiled resident mutation must
fail. Pure refined Array plans exclude List components. Source factories, indices,
casts/algebra/restore and shipping/full53 remain pending; see
[Refined List consumers](../docs/stdlib53-b176-refined-list-consumers.md).
`--native-host <current-test>` is an explicit hashed test-only override; it does
not replace compiled runtime providers or hide a frozen-source difference.

`check_stdlib_list_iterator.py --root <frozen-demo6> --public-directory <fresh-build> --out <fresh-output>`
checks actual native List snapshots in generated foreach functions, complete
integer keys, exact text, independent snapshots, owned projections and failure
versus EOF. Strict O0/O2, real JIT, closed allocation/diagnosticless batches and
compiled implementation controls use the real typed/runtime closure. Linux
`--sanitize` covers only that selected closure. Omitting public-directory is
native-only, not language acceptance. `check_stdlib_list_iterator_regression.py`
checks eight existing fixtures with the same required parameters; an explicit
`--expect-support` is a hashed test-only override, never a compiler override.
Factories, type admission, remaining dynamic dispatch, indices and restoration
remain pending; see [List iteration](../docs/stdlib53-b175-list-iterator-language.md).

`check_stdlib_list_methods.py --root <frozen-demo6> --public-directory <fresh-build> --out <fresh-output>`
checks actual List method Cgen selection, Array/Dict pruning, malformed error
contracts, real C/JIT, and separately optimized resident native operations.
Allocation and diagnosticless scope-entry batches close each ledger; three
compiled real provider mutants must fail. Linux `--sanitize` instruments only
the selected native closure. `--continuation-fixture <current-test>
--continuation-only` is an explicit test-only supplement, not a compiler or
provider override. Factories, index, var dispatch and restoration remain
pending; see [List methods](../docs/stdlib53-b174-list-methods-language.md).

`check_stdlib_list_recipes.py --root <frozen-demo6> --public-directory <fresh-build> --out <fresh-output>`
links the current source compiler/runtime objects on Windows AND Linux. It checks
actual List target schemas, pre-output mutation rejection, O0/O2 native factories,
closed allocation and diagnostic-free scope-entry batches, plus unchanged source
List C/JIT semantics. This is not source List cutover or shipping acceptance; see
[List target contracts](../docs/stdlib53-b173-list-target-recipes.md).

`check_stdlib_list_native.py --root <frozen-demo6> --out <fresh-output>
--graph --restore-plan --batch-plan-prefixes --batch-erased-prefixes --erased-mutants`
checks native sparse List methods and owned, one-step snapshot projections with
full int64 keys. Each erased-method fault prefix has an independent allocation
ledger. Four real compiled mutants must fail the same contracts. Linux
`--sanitize` instruments the selected native closure. Source-language List,
generic var dispatch, shipping and full53 remain separate gates; see
[List native methods](../docs/stdlib53-b172-list-erased-native.md).

- `xl6_toolchain_env.bat`: centralizes TCC, optional Flex/Lemon regeneration tools, XRT, include, lib, and default link settings.
- `bootstrap_tcc.bat`: builds `build\tmp\tcc_bootstrap.exe` from `lib\tcc` with MinGW `gcc` when no `XL6_TCC` override exists.
- `build_xrt_obj.bat`: builds the default runtime object from `lib\xruntime\xruntime.h`; the product contains its exact XRT dependency closure.
- `sync_xrt_snapshot.py`: validates XRT/xruntime maturity, synchronizes both product headers, and regenerates deterministic product metadata, the complete TCC symbol table, and the language capability matrix.
- `gen_xrt_xlang_matrix.py`: validates all low-level runtime symbols, generates the module capability matrix, and maintains the exact xhttp/xws/xregex migration boundary.
- `check_xrt_snapshot.ps1 -CheckIndex`: additionally checks all four staged header assets against staged metadata using raw Git blob bytes, detecting line-ending normalization mismatches before commit.
- `generate_stdlib_index.py`: cross-platform standard-library hash-index generator used by the Linux build.
- `gen_tcc_vfs_resources.py`: cross-platform LZMA VFS resource generator; its output is kept byte-identical with the PowerShell generator.
- `tcc_vfs_manifest_linux_runtime.txt`: minimal Linux runtime VFS resource list for `libxl.so`.
- `tcc_vfs_manifest_linux_xlc.txt`: Linux compiler VFS resource list for `libxlc.so`.
- `clear_release_tmp_files.ps1`: removes transient compiler-run output beneath the release product tree with bounded retries so cleanup fails hard instead of continuing after file-lock errors.
- `clear_test_artifacts.ps1`: removes the `build\test` regression tree through an exact-path safety boundary.
- `run_xlir_guards.ps1`: discovers specialized XLIR semantic guards and supplements the explicit full-regression or RC0 entries without running those entries twice. Standalone guards run directly; workers with mandatory inputs are delegated to the reviewed scenario runner.
- `run_xlir_parameterized_guards.ps1`: builds one current-source public compiler, one runtime-only compiler and one shared contract-driver set, then executes every parameterized XLIR worker through dependency-ordered immutable batch reports.
- `rc0_guard.ps1`: lightweight release-candidate guard for required files, static boundaries, build, command smoke, diagnostics, docs, risk ledger, cgen size, and wiring.

- `check_source_overlay.py`: Windows native compiler-API and CLI overlay gate; strict C host, recursive source/package snapshots, origin diagnostics, bounds, isolation, real Cgen/build/run and source/toolchain SHA-256. Run against an isolated source/runtime directory; Python is only the test driver.

- `check_source_report.py`: Windows native loaded-source/manifest report gate; same-handle bytes/identity, immutable repeated reads, replacement/deletion/limits, public context isolation, recursive CLI hashes and strict option exit status. Requires an isolated runtime and MinGW GCC.

## Guard scripts and inventory

- `check_stdlib_source_identity_faults.py`: forwarding source-unit fault checks for checked overlay/report/completion/import identity; O0/O2 fixed-source and old/mutant rejection controls, not shipping compiler OOM acceptance.
- `check_stdlib_ide_cli_shipping.py`: mandatory same-product Windows/Linux IDE CLI queries, exact snapshots and ranges, checked index/completion/C bindings, overlays and rejection controls.
- `check_stdlib_build_input_scope_shipping.py`: mandatory actual compiler input-scope isolation; four native calling threads, eight independent AOT builds, exact input receipts and execution. TCC remains serialized by its existing API lock.

B66 explicit cleanup gate: `check_stdlib_sequence_clear.py --out <fresh-directory>`
requires `--public-directory` on Windows (first stage that directory with
`stage_xlir_artifact_runtime_sources.ps1`) and supports Linux `--sanitize`.
It checks native typed/erased Array and Stack first-error cleanup, pending-error
priority, complete reverse Drop, reentry refusal, allocation-free clearing and
last-owner callbacks. Minimal/synchronous/async/generator language fixtures
verify source-void/private-bool IR, malformed-contract refusal, strict O0/O2 C,
JIT and AOT. Linux instruments the selected native closure; shared-language
runtime and CLI/JIT are not instrumented. The regular Stack native gates execute
it as an independently frozen child. This is not language Array migration or
whole 53-module acceptance.

B18 time gates: `check_stdlib_time_core.ps1`, `check_stdlib_time_calendar.ps1`,
and `check_stdlib_time_text.ps1` require one immutable current-source
PublicSourceDirectory and separate fresh Directory values. The full Windows
stdlib suite builds the compiler once and executes all three gates. Linux
`check_stdlib_time_calendar.sh <fresh-directory>` covers core/calendar/snapshots,
process-local New York and Lord Howe DST oracles, and seven actual sanitized
native closures. Shared CLI/JIT libraries are not sanitized; their allocation
ledger does not measure physical allocator caches. `check_stdlib_time_text.sh`
adds exact pattern/protocol/DateTime text, native diagnostic OOM, closed bool/time
ABI mutations, and eight actual sanitized program closures. Each gate freezes
its input hashes; only a results.json with Complete=true denotes an accepted
run. These subsets do not replace the 53-module cross-group acceptance.

B19 environment gates: `check_stdlib_environment.ps1` shares that immutable
PublicSourceDirectory and uses a fresh Directory; the full Windows stdlib suite
reuses its existing compiler build. `check_stdlib_environment.sh <fresh-directory>`
tests exact inputs, nullable versus empty values, four closed typed bridges,
real native OOM and concurrent whole snapshots. Its three actual generated
program/native/resident closures use ASan/UBSan/leak detection. External native
writers require synchronization; libc/OS allocations are outside XRT failpoints.

B20a signal scalar gates: `check_stdlib_signal_core.ps1` shares the immutable
PublicSourceDirectory and needs a fresh Directory; Linux uses
`check_stdlib_signal_core.sh <fresh-directory>`. They cover eleven checked
bridges, uint64 totals, enum narrowing, owned names, real native OOM and
restoration of original dispositions. Native watch witnesses verify waiting
for callback retirement and dispatcher restart; only ignored/watched INT is
raised in private processes. Linux sanitizes the native adapter and two actual
generated-program/native/resident closures. This does not accept xlang signal
callbacks, channel/cancellation routes or the full signal/53-module surface.

B20b explicit signal pump gates: `check_stdlib_signal_queue.ps1` uses the same
frozen PublicSourceDirectory and a fresh Directory; Linux uses
`check_stdlib_signal_queue.sh <fresh-directory>`. Native tests exercise bounded
coalescing/saturation, allocation-free recording, transactional snapshots,
owner guards, constructor OOM, once/close retirement races, count conservation,
absolute deadlines and global disposition waits. Language cases verify
owner-thread-only dispatch, both on/once overloads, closure lifetime and errors,
retained class messages, channel backpressure and the TaskGroup cancel entry.
Linux sanitizes actual generated/native/resident closures, not shared CLI/JIT.
This does not accept the full TaskGroup/channel surface or the 53-module goal.

Parser source-differential mode additionally requires
BaselineGeneratedParser, so the old API adapter is never linked to current
generated parser tables and mistaken for an independent baseline.

The files matching `tools/check_*.ps1` are the canonical and exhaustive guard inventory. `check_tool_wiring.ps1` discovers that inventory directly and requires every script to be wired into the full regression and the RC0 guard (or an explicit full-regression-only exception). This README records the stable toolchain entry points and representative cross-cutting guards; it does not duplicate every specialized XLIR semantic gate name.

Representative and cross-cutting guards include:

- `check_async_task_soak.ps1`
- `check_batch_wiring.ps1`
- `check_c_fixture_wiring.ps1`
- `check_c_string_safety.ps1`
- `check_cgen_module_size.ps1`
- `check_cgen_statement_expr_allowlist.ps1`
- `check_cgenrule_docs.ps1`
- `check_cli_temp_cleanup.ps1`
- `check_debugger.ps1`
- `check_profiler.ps1`
- `check_dev_projects.ps1`
- `check_dll_api_boundary.ps1`
- `check_docs_index.ps1`
- `check_example_wiring.ps1`
- `check_extlib_xregex.ps1`
- `check_extlib_xregex.sh`
- `check_extlib_audit.ps1`
- `check_extlib_argon2_bloom.ps1`
- `check_extlib_blake2.ps1`
- `check_extlib_sqlite.ps1`
- `check_extlib_chardet.ps1`
- `check_extlib_graph.ps1`
- `check_extlib_brotli.ps1`
- `check_extlib_mqtt.ps1`
- `check_extlib_serial.ps1`
- `check_extlib_smoke_process.ps1`
- `check_format_extlibs.ps1`
- `check_frontend_fuzz.ps1`
- `check_generated_c_warnings.ps1`
- `check_markdown_links.ps1`
- `check_negative_diagnostics.ps1`
- `check_package_fixtures.ps1`
- `check_package_xrt_symbols.ps1`
- `check_release_extlibs.ps1`
- `check_release_tmp_artifacts.ps1`
- `check_risk_ledger.ps1`
- `check_source_encoding.ps1`
- `check_source_wiring.ps1`
- `check_xlir_contract.ps1`
- `check_xlir_guard_contracts.ps1`：对实际静态守卫做内存内反例检查；不修改生产文件，不代替正常编译守卫和语言／发布验收。
- `check_xlir_cgen_determinism.ps1`
- `check_xlir_cgen_runtime_matrix.ps1`
- `check_xlir_intrinsic_calls.ps1`
- `check_xlir_collection_member_intrinsics.ps1`
- `check_xlir_dynamic_collection_methods.ps1`
- `check_xlir_migration_coverage.ps1`
- `check_xlir_default_backend_boundary.ps1`
- `check_standalone_compiler_vfs.ps1`
- `check_stdlib_coverage.ps1`
- `check_stdlib_dll_symbols.ps1`
- `check_stdlib_examples.ps1`
- `check_stdlib_test_wiring.ps1`
- `check_tcc_export_environment.ps1`
- `check_tcc_vfs_resources.ps1`
- `check_tcc_xrt_contract.ps1`
- `check_test_case_wiring.ps1`
- `check_test_data_wiring.ps1`
- `check_tool_wiring.ps1`
- `check_toolchain_paths.ps1`
- `check_xlang_output_markers.ps1`
- `check_xrt_snapshot.ps1`
- `check_xrt_product_trim.ps1`
- `check_xrt_header_abi.ps1`
- `check_xrt_ownership_contract.ps1`
- `check_xruntime_language_bridge.ps1`

`check_async_task_soak.ps1` runs a focused async/task/concurrency soak guard. The default mode covers direct `xl run` entries plus the `cgen_task_spawn.xl` build/run artifact path; use `-Repeat N -IncludeHeavy` before release cuts to include the larger `release\win_x64\examples\language/concurrency/task_api.xl` and `cgen_task_api.xl` paths.

`check_frontend_fuzz.ps1` builds and runs the deterministic lexer/parser mutation harness. CI enables `-Sanitize` on Linux so address and undefined-behavior failures stop the build; the normal Windows suite runs the same corpus without requiring an external sanitizer runtime.

`check_generated_c_warnings.ps1` compiles representative generated C translation units with GCC warning errors for missing returns and incompatible pointer types. It is part of both the full artifact-closure suite and the RC0 guard.

`check_debugger.ps1` runs `check_debugger.py` against the active Windows SDK. The Python suite drives real CLI, DAP, JIT and embedded processes on Windows and Linux. For bounded Windows GUI coverage run `python ide/tools/check_debugger.py` with a matched IDE and SDK. See the [debugging guide](../docs/xlang-dap.md).

`check_release_tmp_artifacts.ps1` validates generated test text and also rejects tracked workspace-only output, control characters in tracked filenames, and unclassified files at the `demo6` root. Build products may remain ignored locally, but they cannot silently enter the source baseline.

`check_extlib_mqtt.ps1` keeps the Phase 1 entry point and runs `check_extlib_protocols.py` with Python 3. It checks that the old standalone `mqtt` and `redis` packages have been removed, validates the installed `xmqtt` and `xredis` inputs, and runs the focused cases, compatibility tests and paired C/xlang examples through JIT and AOT. All network tests use local peers. `check_extlib_mqtt.sh` checks the two MQTT C examples under Linux ASan/UBSan.

`check_extlib_serial.ps1` verifies the serial C ABI and generated prototypes, allocation-failure handling, JIT/AOT behavior, C/xlang example parity, and fixed-build hashes without requiring a physical serial device.
Each run uses a unique directory under `-WorkRoot` or the system temporary directory. The script removes that directory after success or failure and writes a sibling `serial_guard_<id>.json` report. Timeouts and process launch errors fail the run even for negative tests.

`check_extlib_argon2_bloom.ps1` verifies exact generated prototypes against the public C headers, malformed parameters and serialization, isolated allocation failures, C/xlang JIT/AOT, tutorials and paired golden-output examples. It uses the pinned XRT snapshot; vendor-only constant-range warnings are locally excluded, not the native ABI checks. The saved report records inputs and does not certify untested algorithm performance or deployment limits.

`check_extlib_argon2_bloom.sh` repeats the independent C tests and paired C examples with Linux ASan/UBSan. Allocation tests separately inject ordinary heap and temporary-arena backing failures through public XRT APIs; no compiler or runtime snapshot edits are needed. This is not a Linux xlang JIT/AOT certification.

`check_extlib_brotli.ps1` verifies standard-stream interoperability, split boundaries, resource limits, recoverable backend allocation failures, callback exception/cancellation and atomic file replacement, all 23 generated bridge prototypes, and matching C/xlang example output under JIT/AOT and GCC. `check_extlib_brotli.sh` repeats independent C and allocation tests with Linux ASan/UBSan and a shared golden output. Both use the repository runtime snapshot; neither certifies untested platforms or benchmark performance.

`check_extlib_blake2.ps1` verifies 216 independent known answers, exact digest/key sizes, snapshot/clone/reset behavior, reader cancellation and errors, ordinary and temporary allocation failures, independent native threads, all 38 generated bridge prototypes, and C/xlang JIT/AOT/GCC example parity. `check_extlib_blake2.sh` repeats independent C tests with ASan/UBSan and leak detection; it does not certify Linux xlang, 32-bit/ARM or benchmark performance.

`check_extlib_sqlite.ps1` verifies all generated native prototypes and immutable constants, SQLite and XRT allocation failures, statement/connection lifetimes, binary and NUL text, independent threads, UTF-8 database paths, lock contention, and C/xlang JIT/AOT/GCC examples. `check_extlib_sqlite.sh` runs independent C tests and the paired example with ASan/UBSan/leak detection. Neither gate certifies power-loss recovery, network filesystems, cross-process WAL faults or untested platforms.

`check_extlib_chardet.ps1` 验证 10 个实际生成原型、Unicode/BOM 字节边界、静态名称借用期、无分配路径、线程、C/XL JIT/AOT 同输出与两种 DLL 的上下文复用。`check_extlib_chardet.sh` 验证 Linux 独立 C 的 ASan/UBSan、泄漏及可选 LP64 原型。它不代表共享 string 的 NUL 边界已经修复。

`check_extlib_graph.ps1` 验证九个实际生成原型、128 组独立参照图、容量与非法输入、218 个分配失败点、线程、C/XL JIT/AOT 及两种 DLL 复用；共享字符串失败另行记录，不算通过项。`check_extlib_graph.sh` 验证 Linux 独立 C 的 ASan/UBSan、泄漏及可选 LP64 原型。两个包的门禁均保留输入和构建哈希，不认证 Linux xlang、32 位/ARM、TSan 或完整性能范围。

`check_extlib_aho.ps1` verifies all 41 generated native prototypes, binary matching and random chunk/pause differential tests, ownership/state/error boundaries, allocation failures, concurrent independent scans of one immutable automaton, typed factory rejection, and C/xlang JIT/AOT/GCC examples against fixed output. `check_extlib_aho.sh` runs the independent C tests and examples with ASan/UBSan/leak detection. Neither certifies Linux xlang, concurrent use of one scanner or benchmark performance.

`check_extlib_blake3.ps1` verifies the pinned portable backend and 35 upstream vectors in three modes and six output lengths, all 23 generated native prototypes, failed-state recovery, reader/callback/Unicode boundaries, allocation failures, independent threads and C/xlang JIT/AOT/GCC examples. `check_extlib_blake3.sh` runs the independent C tests and paired example under Linux ASan/UBSan/leak detection. Both compare input inventories before and after execution, including additions and removals. These gates do not certify Linux xlang, concurrent mutation of one hasher, SIMD performance or cryptographic review.

`check_extlib_xxhash.ps1` verifies the locked XXH32/XXH64 backend, 124 independent known answers, generated native prototypes, unsigned seeds/digests, UTF-8, state recovery, borrowed readers, cancellation and callback exceptions, allocation failures, four independent threads, and paired C/xlang JIT/AOT/GCC examples. `check_extlib_xxhash.sh` repeats independent C tests and example parity under Linux ASan/UBSan/leak detection. Both capture and compare the input file set and hashes; neither certifies XXH3 language APIs, Linux xlang, shared mutable objects, 32-bit/ARM or benchmarks.

`check_extlib_crc32.ps1` verifies CRC-32/ISO-HDLC with fixed answers and 1536 independent bitwise differential cases, all generated native prototypes, UTF-8/Buffer inputs, reset recovery, borrowed readers, cancellation and callback exceptions, allocation failures, concurrent first initialization, and C/xlang JIT/AOT/GCC examples. `check_extlib_crc32.sh` runs the independent C tests and paired output under Linux ASan/UBSan/leak detection. Input hashes and added/removed files are checked. Neither gate certifies Linux xlang, a big-endian target, shared mutable hasher concurrency or throughput.

`check_extlib_md5.ps1` verifies the package's reuse of XRT MD5: 149 independent known-answer vectors at 8 address offsets, padding/chunks, million-a, exact generated native prototypes, UTF-8/Buffer inputs, borrowed readers, callback cancellation/errors, reset recovery, allocation faults, four independent concurrent objects, and C/xlang JIT/AOT/GCC examples. `check_extlib_md5.sh` runs standalone/core/native C and paired output under Linux ASan/UBSan/leak detection. Gates check input hashes and added/removed files. This is not Linux xlang, big-endian, 32-bit/ARM, shared mutable object or performance certification.

`check_extlib_murmur3.ps1` verifies x86_32 and x64_128 against 576 independently generated vectors at 8 address offsets, all 23 generated prototypes, UTF-8/Buffer inputs, streaming snapshots and clones, failed-state reset, borrowed readers, callbacks, cancellation, allocation faults, four independent threads and two paired C/xlang JIT/AOT/GCC examples. `check_extlib_murmur3.sh` repeats standalone/core/native C and example parity under Linux ASan/UBSan/leak detection. Both capture the input set and hashes. Neither gate certifies Linux xlang, shared mutable objects, big-endian or 32-bit/ARM execution, performance or resistance to adversarial collisions.

`check_extlib_helper_boundaries.ps1` checks MySQL protocol/text helpers (16384 known status combinations, selected command/capability/error mappings, long retained text, UTF-8 and DSN/port rejection) and FAISS scalar CSV distance helpers through strict GCC and C/xlang JIT/AOT. It also checks matched C/xlang MySQL examples against golden output. `check_extlib_helper_boundaries.sh` checks independent C boundaries and example output under Linux ASan/UBSan/leak detection. These gates do not certify a database connection, vector index, either whole package, concurrent access or allocation failures. They freeze the tested input set and hashes.

`audit_extlib_ecosystem.ps1` inventories manifest-declared sources and suite registration without claiming execution or release readiness. Its `xlang-extlib-ecosystem-2` review labels do not classify a small implementation or a defensive failure return as a placeholder. `check_extlib_audit.ps1` verifies these distinctions with synthetic valid, invalid, transitive-dependency and ABI-review fixtures.

`smoke_extlib_catalog.ps1` runs registered focused cases and manifest `coverage.tests` in bounded child processes, captures stdout/stderr and exit codes, and binds results to source/product hashes. It skips platform-suite packages unless selected explicitly with `-Package`, supports `-FocusedOnly` and `-StartAt`, and records unselected focused files. `check_extlib_smoke_process.ps1` checks UTF-8 capture, argument quoting, timeout, child cleanup and launch failures. Passing this JIT smoke does not imply C/AOT, examples, all APIs, all platforms or production acceptance.

`check_xrt_ownership_contract.ps1` prevents the removed XRT object-mode compatibility layer from returning. xlang uses retain, ownership transfer and explicit clone/copy; synchronization primitives provide cross-thread publication and visibility.

`check_linux_embedded_resources.py` compares the actual resource tables loaded
from Linux `libxl.so` and `libxlc.so` with their current manifest inventories and
source bytes, independently decoding LZMA with Python's standard library. It
rejects missing, renamed, stale and length/encoding-invalid resources, verifies
unchanged inputs and writes a fresh report. `test_linux.sh` runs its mutation
tests and product check before integration tests. This is resource freshness
evidence, not a self-hosting, Linux TCC unload or 53-module acceptance claim.

`check_stdlib_text_values.sh` verifies Linux B1-B4 editing/query/binary/glob/
distance, eager split/join and owned lazy iterators. It batches 14 strict C/JIT/
AOT fixtures and 17 rejection cases, determinism, IR mutations, native OOM,
cross-thread iterator boundaries, actual AOT/native-plan equality and sanitized
pruned XRT/resident/program closures. Within a frozen input inventory it compiles
each resident component once and caches identical native units separately for
normal and debug roots; only successful compilations enter the cache. It collects
failed groups before reporting failure. Shared CLI/JIT is not sanitizer-certified;
this gate does not imply all-thread OOM or 53-module acceptance.

`check_xrt_header_abi.ps1` compiles the XRT declaration SDK and xlang private runtime header in all supported include orders. It rejects duplicate declarations, type-layout drift and the historical `str` signedness mismatch.

`check_extlib_sdk_features.ps1` stages a frozen CLI and the current SDK assets using the compiler VFS manifest. It checks C and xlang package JIT/AOT against real percent-codec, zlib and typed-array calls, including module selection after injected declarations. The test package declares its AOT module requirements explicitly. Results freeze input hashes; no release executable or runtime implementation is rebuilt. This does not certify embedded-only resources in an older executable. Upstream `tools/test_declaration_features.py` compares exact selected macro closures with implementation headers, including empty selection, exclusions, late selection, repeated inclusion, cross-product include order and compiling implementations after declarations. A partially selected complete header included before the SDK can still hide later declarations via public header guards; that separate pre-existing boundary is not covered as supported.

`check_xrt_product_trim.ps1` builds minimal and typed representative programs, verifies that both use one xruntime implementation product, and rejects duplicate core implementation or unnecessary typed module retention.

`check_xruntime_language_bridge.ps1` fixes the native-container bridge contract: collection algebra and dictionary merge call xruntime directly, storage controls stay available to xlang, and signed bounds are validated before conversion.

`check_extlib_sha3.ps1` checks SHA3-224/256/384/512 and SHAKE128/256 against 546 independent OpenSSL boundary vectors at eight address offsets and 12 known answers, every short-input split, exact generated native prototypes, strict lengths, UTF-8/Buffer inputs, stream snapshots and clones, failed-state reset, borrowed readers, callbacks, cancellation, 176 allocation fault positions, four independent threads and paired C/xlang JIT/AOT/GCC examples. `check_extlib_sha3.sh` runs standalone/core/native C and example parity under Linux ASan/UBSan/leak detection. Both freeze input sets and hashes. This is not cryptographic certification, Linux xlang, big-endian, 32-bit/ARM, shared mutable hasher concurrency or throughput certification. The optional Node/OpenSSL fixture generator is test-only and can independently check stored answers with `--check`.

## Maintenance

`check_extlib_xregex.ps1` verifies all 49 generated native prototypes, the single
resident regex engine contract, owning matcher/splitter inputs, allocation-failure
cleanup and C/xlang JIT/AOT example parity. `check_extlib_xregex.sh` repeats the
standalone C ownership and OOM tests under Linux ASan/UBSan and leak detection,
and can validate the actual generated prototypes on LP64. The main Linux suite
also runs the package through JIT and independent ELF AOT. These checks do not
certify concurrent mutation of one matcher, untested platforms or performance.

`check_stdlib_io_console.ps1` prepares the native toolchain once per batch and
validates merged byte IO, independent line values, allocation-failure propagation,
custom reader/writer protocols, explicit length clamping, strict UTF-8/EOF input,
deterministic declarations-only generated C and JIT/AOT. It runs terminal events,
finally and return cleanup in an invisible private Windows console and checks exact
mode/cursor restoration, plus regressions for the separate advanced file namespace.
The sibling XRT PTY gate covers POSIX input parsing;
this is not a claim of Linux xlang integration or a TUI framework.

`check_extlib_siphash128.ps1` checks the separate 128-bit extension: package
source selection excludes the XRT 64-bit keyed-hash module, xlang JIT/AOT and
generated-C syntax pass fixed vectors and streaming tests, and the C engine
passes a strict standalone build. The retired combined-package scripts have been
removed; the default 64-bit API is tested by `stdlib_siphash.xl`.

`check_xlir_pending_exception_route.ps1` now runs the full pending-error matrix by default (`-FullOutcome` remains a compatible alias). It covers post-try routing, managed/nested finally, nullable diagnostics and real OOM, return/break/continue overrides, internal catches, and actual await/yield suspension. Explicit pending-error owners, cleanup-preservation causes, cancellation and async/generator error-frame lifetimes are mutation-tested before C/header output; both fixtures have strict-C allocation-balance tests, deterministic C/header and C-host JIT/AOT runs. Cancellation/closed-Future terminal cleanup and other untested continuation combinations are not implied by this matrix.

`check_xlir_return_projection_owner.ps1` checks physical owner reads separately from flow-narrowed observations. Its runtime matrix covers single/product returns, repeated aliases, class widening, boxed scalars, nullable strings, partial evaluation, finally, mutable capture cells and both branches of conditional/coalesce results, with nullable diagnostics, real OOM and cleanup rollback. SSA producer ownership is shared by lowering and continuation analysis; product construction rejects untransferred borrows and duplicate acquired owners. A unique temporary initializer must dominate its read and preserve its acquisition identity; multiple branch initializers require an exact CFG activation and independently owned input on every branch. STORE/MOVE cannot manufacture ownership. The gate includes producer-ABI table checks, mutation rejection before C/header output, strict allocation balance, deterministic C/header, C-host JIT/AOT and the original cgen_var_return_exprs C ABI host. This does not claim a complete global affine-use proof across all local stores and managed SSA consumers.

- `run_release_core_batch.ps1` collects the focused core repair regression without fail-fast. It builds one current-source driver, freezes compiler/runtime hashes, supplies the default-backend worker's required directories and retains each log plus `results.json`. Its 26 checks are not a replacement for full RC0 or all parameterized scenarios.
- `check_stdlib_fs_posix.sh --host-only <fresh-evidence-directory>` runs the same 38 filesystem fixtures through the actual Linux TinyCC JIT and standalone ELF AOT, with isolated fixture data under `work/build/test` and per-case exit codes in `results.tsv`. The default mode separately validates strict GCC-generated C. Prepare binary archive vectors with `check_stdlib_vfs.ps1` first.
- New `check_*.ps1` files must be wired into `test.bat` or one of the `test/suites/*.bat` full-regression suites.
- New `check_*.ps1` files must also be wired into `rc0_guard.ps1`, unless explicitly listed as a full-regression-only exception in `check_tool_wiring.ps1`.
- Do not hand-maintain a second exhaustive filename list in documentation; `check_tool_wiring.ps1` enumerates `tools/check_*.ps1` and validates each discovered script.
- Keep batch scripts ASCII where practical and keep toolchain paths centralized through `xl6_toolchain_env.bat`.
- Synchronize XRT/xruntime with `python tools/sync_xrt_snapshot.py --sync --xrt-root <path>`; never edit either vendored product header or its metadata by hand.
- `build.bat` must run on a clean Windows machine with MinGW in `PATH`.
- `build.sh` dispatches to `build_linux.sh` on Linux and to `build.bat` through `cmd.exe` on Windows.
- Linux builds require GCC, GNU Make and Python 3, but do not require a preinstalled TCC.
- Flex/Lemon are only required when `XL6_REGEN_GRAMMAR=1`.

`check_xlir_scalar_component_kernel.sh` is the Linux B10 scalar/graph gate, wired
into `test_linux.sh`. It requires a current `build_linux.sh` build and a fresh
evidence directory. The gate exercises the production component-set closure
kernel through 257 nodes against an independent Floyd oracle, validates the
actual resident graph and native Future/network IR contracts, and checks safe
signed-minimum constants, corrupted-IR refusal before C/header output, strict
generated C, TinyCC JIT and standalone AOT. ASan/UBSan instrument the generic
set and signed generated-C host, not the linked shared libraries. This is a
scoped compiler foundation batch, not completion of all 53 stdlib modules.

`check_xlir_string_join.ps1` is the B11 frozen current-source string matrix.
The legacy bridges/repeat entry scripts delegate to it; custom mutable validation
drivers are no longer accepted as evidence. It verifies exact view/typed-result
ABIs, ten bad declarations, in-memory char conversion corruption, deterministic
outputs, native thread/OOM oracles, logical allocation failure propagation and
strict C/JIT/AOT. `check_xlir_string_join.sh OUT` now uses the current Linux release
compiler and a fresh evidence directory; it regenerates native outputs on Linux
rather than compiling historical Windows C. ASan/UBSan instrument the selected
native providers; generated libxl hosts use logical accounting. Both require a
separate actual-artifact closure check and do not claim full RC0/53 completion.

B12 extends the same gates with the bounded shared literal scanner, real lexer
positions, nested same-quote interpolation, ten literal/semantic negatives and
10000 real frontend fuzz iterations. `xlir_literal_span_contract.c` additionally
checks 101301 exact-buffer/truncation/lexer cases. The nested fixture covers owned
array/list string reads and compound updates with a complete logical OOM sweep;
IR uses the existing checked owning projection instead of an aborting read.
Linux ASan/UBSan now instrument the scanner and actual lexer/parser/fuzz as well
as selected native providers. Ten actual artifact closures remain independently
verified; this is still a scoped batch, not all 53 modules or whole RC0.

B13 `check_xlir_regex_values.ps1` is a reviewed central scenario with a frozen
PublicSourceDirectory and fresh Directory. Its Linux companion
`check_stdlib_regex.sh` is wired through test_linux.sh. Both cover compile budgets,
immutable independent find/at/full snapshots, exact NUL spans, ABI mutations and
negatives, native/threaded/OOM oracles and managed logical OOM. The artifact gate
independently checks actual AOT native assembly and CORE/MATCH pruning for three
fixtures. Replacement, all/split/set and Pattern are deliberately not claimed.

## Process configuration/run batch

`check_stdlib_process_run.ps1` requires a frozen full PublicSourceDirectory and
fresh Directory. Its Linux companion is wired into test_linux.sh. Both exercise
owned OS-text configuration, exact bytes input/output, independent result/status,
concurrent dual drains, cancellation/deadlines and logical OOM, with closed ABI,
owner and effect mutations/negatives and deterministic strict C/JIT/AOT. Linux
instruments actual XRT/resident/program closures; shared CLI/JIT is uninstrumented.
The POSIX launch-plan prefix sweep verifies every argument-copy failure and
cleanup. Live Process now adds real child ownership/unique stream lease,
parent-drop survival, nullable timeout/independent status, and factory OOM
rollback with explicit private waiter retirement in the native fixture.
Typed Process.waitAsync also covers prompt language cancellation, shared native
source isolation, parent-drop survival and native mapper/pending/terminal OOM
prefixes with explicit waiter retirement. Three generated live paths now sweep
every current-thread logical allocation prefix (native factory, managed boxing,
owned streams/status and parent drop) through the first no-hit. An actual native
Spawn observer joins private waiter tails; it does not mock results or give the
public API a waiter-join guarantee. Other-thread allocations are not injected.
Four generated Process Future paths additionally sweep the whole current-thread
logical allocation prefix: terminal/repeated wait, parent drop and explicit
cancellation. Tests use a typed catch and exact Future state, retire real
children/private waiters and the continuation executor, and require the first
no-hit. Only an observed failure of the optional CANCELLED diagnostic allocation
may preserve successful cancellation instead of MemoryError; no other error is
accepted. `-FutureOnly` (Linux `--future-only` after Directory) runs six Future
language fixtures, four exact ABI negatives and native factory/mapper prefixes;
results explicitly record the subset. Compilation/results are fresh and inputs
frozen; this mode does not claim other process or 53-module total acceptance.
Other-thread injection and Process Future provider-unload acceptance remain pending.
A native pipeline preflight additionally sweeps every calling-thread allocation
prefix for success and last-stage launch failure, with selected modules and
MODULE_ALL. It requires intact unrelated stdin, exact per-stage binary stderr,
collector-owned waiter retirement and balanced allocation ledgers. Linux
instruments both native profiles. The production initialization/first-error/
waiter fixes are recorded in stdlib53 B28a. B28b additionally covers public typed
ProcessPipeline/PipelineResult/ProcessStageResult, owned stage configuration
snapshots, exact binary input/output and independent per-stage stderr/status.
Its generated pipeline sweeps the complete calling-thread allocation prefix,
including native factories and managed boxing, through the first no-hit.
Configuration-only and executing artifacts verify two separate resident
components and actual native pruning; Linux instruments the actual generated
XRT/resident/program closures, including the debug OOM witness. This collector
retires its own waiters; no extra Spawn observer hides a retirement defect.
File redirection/PTY remain later batches;
passing this gate does not complete the seven process modules or all 53 modules.
The same gates cover process.open input/error transport with a controlled
association launcher (never claim OS launch acceptance), a real XRT terminal
capability probe, exact support ABI/effect negatives, and separately pruned
open-only/terminal-only artifacts. PTY sessions are still a later batch.

## Explicit Future producer cancellation

`check_stdlib_process_future_module.ps1` accepts a frozen full current-source
PublicSourceDirectory and fresh Directory; `check_stdlib_process_future_module.sh`
freezes Linux inputs and instruments the actual ELF and source API/XRT/resident
host with ASan/UBSan/leaks. Both verify one Process/two pending awaits, cancellation
isolation, independent exit statuses and an externally retained status pinning
its code after Future release. Windows performs actual FreeLibrary and TCC
delete/MEM_FREE; Linux performs actual dlclose/RTLD_NOLOAD refusal. The native
observer supplies real EOF and joins private waiter tails, not a public wait
promise. TCC's provider allocator/cache is checked separately. The Windows
`-GlobalNativeHandles` option and Linux second argument `globals` select the
owning module-global Command/Process fixture; default selects scoped ownership.
Both test exact resident native Ops+Trace admission, three pre-trace refusals,
invalid policy keeping its input slot, the complete native boxing allocation
prefix and first no-hit, 29 typed/lowered policy mutations rejected before C/H,
and a raw status handle surviving actual unmapping of its generated class code.
These gates do not replace per-artifact pruning, Linux TCC, other native policies
or total 53-module acceptance. The B32 diagnosis remains documented under
`test/fixtures/process_module_pending`; its fixture is now an accepted case in
`test/cases/xlir_process_future_module_globals.xl`.

`check_xlir_future_cancel_core.ps1` requires a frozen full source build and fresh
Directory; `check_xlir_future_cancel_core.sh` freezes the Linux SDK/source inputs.
Both check the actual producer node, outside-lock publication handshake, V1
ownership admission, ambient/OOM, terminal/source/commit/close races and canonical
generated cancellation with catch/finally. GCC O0/O2 and TCC preserve the prior
2106 interruption/300 race population and add 150 explicit public requests/50
provisional-successor cancels. Linux instruments the complete kernel closure;
that is not a per-program pruning, module-unload or 53-module acceptance claim.

`check_stdlib_buffer_values.ps1` verifies the current-source Buffer value/range
adapters and independent byte snapshot iterator through strict C, JIT and AOT,
five private-field/owner/ABI refusals, and actual selected XRT allocation-failure,
thread and allocator reentry checks. It freezes source, staged SDK and object
hashes and preserves prior runs. Legacy Buffer core/codecs, Linux and the total
53-module release boundary remain separate work; this gate is not that proof.

`check_stdlib_buffer_values.sh` runs the same six positive and five negative
fixtures, actual XRT allocation prefixes, strict C/JIT/AOT and instrumented
generated/resident/native closure ASan/UBSan/leak checks on Linux. The legacy
Buffer fixture's authentic C helper explicitly selects the existing full-XRT
input policy; pure-language fixtures verify the actual pruned native plan.
The shared CLI/JIT is not instrumented; legacy core/codecs remain separate work.

`check_xlir_module_product_globals.ps1` and `.sh` freeze current products/source
and run nine positive/five negative module-product/global/capture/print fixtures.
They verify canonical binding/storage/cell identities, original memory-error
propagation, strict C/JIT/AOT and actual selected native/resident artifacts.
Four new fixtures scan every logical allocation prefix through the first no-hit,
with balanced live/count/byte totals and idempotent module cleanup. The debug
probe is a separate C translation unit using actual SDK types, not duplicate
ABI layouts. Linux separately sanitizes real pruned generated/resident/native
closures; its full shared debug XRT OOM harness and CLI/JIT are not instrumented.
This does not certify every product/capture combination or all 53 modules.

`check_stdlib_buffer_codecs.ps1` and `.sh` freeze seven positive/four negative
fixtures for exact Hex/Base64, static/free native factory ABI and legacy Buffer
regressions. They verify actual pruned C/JIT/AOT closures, independent native
vectors and complete logical allocation prefixes, including managed factory
failure cleanup. Linux sanitizes real selected native/resident/generated closures;
shared CLI/JIT and the separate full shared debug-XRT harness are not instrumented.
`check_xlir_buffer_codec_ir.py` checks exact class/field/destructor identities.
Neither gate certifies legacy Buffer core or all 53 modules.

`check_stdlib_buffer_core.ps1` and `.sh` freeze five positive/three negative
fixtures for direct Buffer factories, u8 indexing, copy/fill and byte queries.
They check core/query pruning, exact class/field/destructor identities, native
vectors and all logical allocation prefixes through first no-hit. Failed growth
must preserve data/capacity and the original memory error; cleanup preserves
errors and balances allocation totals. Linux sanitizes the actual selected
generated/resident/native closures, not shared CLI/JIT or full shared debug XRT.
Trusted C pointer escapes and legacy file/network conversions remain separate.
`check_xlir_buffer_core_ir.py` rejects a return to the retired Buffer profile.

`check_stdlib_stack_native.ps1` / `.sh` freeze eighteen Stack positives,
three nullable dependency probes and sixteen negatives against current sources.
They cover actual typed-stack C/JIT/AOT/pruned
artifacts, six exact tuple mutations and parameter lifetime fact mutations,
exact owned/value pop/peek/peekAt result/effect mutations before C output,
bool/optional tryPop/tryPeek/tryPeekAt product-field mutations,
char/bytes TypeId refusal, all byte values, embedded NUL, value write isolation,
nullable elements, retained references, continuation cleanup and reentrant release.
Seven immutable nullable scalar profiles share canonical C carriers, delegate
copy/move/compare/hash to xrttype, ignore inactive payload/padding and select only
used resident descriptors. Literal-fit and width/identity refusal, finally/async/
closure/generator transport, and descriptor-free ordinary values/raw queues are
covered; the AVL probe selects only its used nullable value profile.
Eight native OOM paths and the original/value/owned/try/nullable language fixtures run every
allocation prefix through the first no-hit, preserving the original error and
exact allocation totals. Language allocation injection covers the calling thread,
not every background thread.
The Linux gate sanitizes actual selected generated/resident/native closures;
shared CLI/JIT and full shared debug XRT are not instrumented. Exact direct
owned-return and try/outcome APIs are covered. The three old caller-writeback
methods and their IR/Cgen/native exports are removed: semantic negatives,
generated declarations and actual linked symbol sets guard their retirement.
Batch/FixedStack, other containers and all 53 modules remain pending.

`check_stdlib_stack_ownership.ps1` / `.sh` validate the actual counted native
wrapper and every strong element slot, including duplicate edges, shared
shells, self/mutual cycles, rooted abort, weak quarantine and opaque refusal.
Native-thread probes cover callback tails outside the owning mutation and
cross-thread freezes; real create/refresh/commit OOM prefixes run through the
first no-hit with original MemoryError and exact allocator totals. Linux
sanitizes selected native graph/lifecycle code, not the shared public compiler.
Both platforms execute source/XLIR/JIT/retire cycles through the public API;
Windows additionally measures real TCC MEM_FREE at host O0/O2. The optional
Windows `-Fixture` / Linux second argument selects the exact recorded source;
the core suite also runs `test/fixtures/stdlib53_pending/stack_detached_cycle.xl`,
the original detached class/Stack code-lease-island regression. V4 discovers
physical borrowed backing anchors before every semantic duty and Commit,
never subtracting them as owning slots. Actual selected Class/Stack/code-lease
vectors cover foreign owners, original shell retirement before a copied island,
alias/deep-copy rooted abort, new finalizer islands, peer resurrection, and
the complete allocation prefixes through first no-hit. A borrowed finalizing
receiver itself remains non-retainable under the existing XRT contract. This is
an ownership prerequisite; direct owned-return APIs are separately covered by
the native Stack gate. This does not complete legacy Into retirement,
try/outcome products, batch/FixedStack or the remaining 53-module acceptance. Class-family
discovery does not certify arbitrary policies, other families of disconnected
cycles or every possible cross-module owning graph.

`check_stdlib_value_admission_native.py --out <fresh-directory>` validates the
data-only boxed language element domains: signed/narrow unsigned bounds,
lossless f32, exact char/string/bytes/time, nullable presence and bound nominal
identity refusal. It checks allocation-free/error-transparent predicates,
status/output projections, consuming collection validation, destructive cleanup
error preservation and every actual allocation prefix at O0/O2. Linux
`--sanitize` instruments its complete selected resident/native closure with
ASan/UBSan/leaks; the symbol check excludes Array/Stack and unrelated facades.

`check_stdlib_collection_admission.py --out <fresh-directory>` checks two
language fixtures through deterministic IR/C, strict O0/O2 C, JIT and AOT.
Windows requires `--public-directory <full-current-source-driver>` and the
driver's `stage_xlir_artifact_runtime_sources.ps1` deployment first. The gate
matches emitted rule/nullable/identity arguments to verified IR type facts,
checks narrow integer and Xid-as-bytes refusal, exact nullable/NUL values and
bytes read/write independence. Its strict C links the real shared runtime;
Linux `--sanitize` instruments generated C and the host, NOT those shared
libraries. Commands have a 60-second deadline; only the measured O2 sanitizer
compiler step has a 180-second budget, with timings and timeout failures saved.
`check_xlir_artifact_runtime.ps1` independently verifies selected
native closure pruning. None of these gates certifies language Array's complete
native-carrier migration, recursive element admission or all 53 modules.

Both admission gates also support `--nominal`. The native gate selects the
independent class/protocol identity component (without the primitive facade)
and verifies inheritance, closed witness tags, nullable presence, exact bound
non-object identity and invalid schemas with allocation/error-transparent
predicates and complete consuming-validation failure prefixes. Its identity
schema is borrowed for a synchronous call, NOT retained as an Array owner policy.
The language gate checks all four erased collection imports, rejection keeping
the destination unchanged, class/protocol dispatch and Xid versus plain bytes.
Both language modes compile a current-compiler mutation host, reject forged
family/set/nullable and unrelated instruction fields before any C/header output,
restore each fact and require canonical C equality. Matching uses resident
predicates and immutable verified identity data, not per-artifact matcher code.

`check_stdlib_array_admission.py --out <fresh-directory>` checks owned native
Array reference-element policies: ANY/bytes or `--nominal` class/protocol/exact
identity domains, distinct nullable-owner/base-value identities, write-time
typed/erased rejection before allocation, clone/cursor policy ownership, bulk
append policy equivalence, invalid physical layouts/schemas and profiled
Array/cursor cycle retirement. Each mode runs strict O0/O2 C and four complete
logical-allocation prefixes per level through the first no-hit, with the full
memory ledger checked. Linux `--sanitize` instruments the selected native and
resident closure, including stack-use-after-return and leaks; actual symbols
exclude the other admission flavor and unrelated/snapshot-only facades.
`--shared` instead checks the actual product ABI (Linux dynamic export table);
it does not certify pruning, and sanitizers instrument only its host.
The ordinary `check_stdlib_array_native.py` now executes both selected-native
modes as independently frozen child gates; the Stack/Sequence ownership parent
therefore exercises them on its existing regular path. No new default library
API, arbitrary C identity unforgeability, recursive element closure or complete
language Array/53-module migration is claimed.

`check_stdlib_array_defaults.py --out <fresh-directory>` checks the separate
resident boxed-array resize/default closure, not native Sequence migration.
It verifies all nine value tags, aliases/snapshots, refusal before allocation,
unchanged contents/count/capacity on validation/allocation failure, and strict
O0/O2 full allocation prefixes. Linux `--sanitize` instruments that closure;
`--shared` instead checks the actual product ABI (host-only instrumentation).
The regular native Array gate executes it as an independently frozen child.
`check_stdlib_collection_admission.py --defaults` adds current-compiler mutation,
canonical C, strict O0/O2, JIT and AOT checks for logical defaults and immediate
may-raise outcomes, including async/generator cleanup and committed-shrink
destructor errors. It also covers exact binary32 boxing without foreign identity.
It does not claim rollback of an already committed shrink after a destructor
error, native language Array migration, or complete 53-module acceptance.

`check_stdlib_array_primitive_admission.py --out <fresh-directory>` checks the
owned scalar/text/nullable native Array policies in eleven independently linked
physical closures. Strict O0/O2 vectors cover exact integer domains, binary32,
Unicode scalars, NUL text, nullable presence, nominal IDs, aliases, cloned policy,
cursor retirement, bulk-policy equivalence, refusal before allocation, pending
error transparency and complete logical allocation prefixes. Symbol checks
require only the selected optional physical factory/codecs. Linux `--sanitize`
instruments the full closure; `--shared` instead tests the actual product ABI
(host-only instrumentation), not pruning. The ordinary native Array gate runs
this independently frozen child on the existing ownership regression path.
Native typed resize now preserves contents/count/capacity and both storage
addresses on allocation/default-initialization failure, matching language boxed
resize. The primitive gate checks these identities through the actual native
owner under full fault prefixes. The canonical xruntime module and single-header
tests additionally exercise fallible defaults, reverse cleanup, primary errors,
allocator reentry and over-alignment; this is not a Cgen compensating adapter.
Neither native language Array migration nor whole 53-module acceptance is claimed
by this gate.

`check_stdlib_array_input.py` also validates the split Future aggregate V2 ABI
and optional native-owned metadata. Its metadata host instruments the resident
metadata/legacy bridge on Linux and checks exact owned UTF-8/NUL names, 1000
physical lifetimes, accepted-thread cooperative cancellation, and fourteen
complete O0/O2 allocation prefixes. Shared XRT remains outside this sanitizer
scope. `xlir_future_metadata_contract.c` rejects typed no-raise/borrow corruption
and missing or merged lowered error outcomes before C/header emission. The
metadata-only product must omit the aggregate kernel, Array adapter and legacy
Future bridge. Observation times are not actual task submission/completion.

`check_stdlib_collection_count.py` closes the ordinary, tagged-nullable and
open-var `.length` consumer contracts. It checks the actual native ARRAY BUSY
pin/domain, wire Array/List/Dict/Set, absence versus type errors, zero-allocation
scalar/present reads and complete owned-box allocation prefixes at O0/O2.
Its leaf declaration header compiles pedantically without XRT/Sequence headers,
runtime libraries or additional private include search paths.
`--language --public-directory <current-source>` adds pre-output IR/outcome
corruption refusal, deterministic C/IR, strict generated C, sync/async/generator,
JIT/AOT, normal module lifetime, and actual generated functions called with
native storage. `--sanitize` is Linux-only: standalone instruments the selected
native closure; `--shared` and language runs instrument host/generated C only.
The Array/Stack parent paths freeze and invoke this child. Independent artifact
checks require only CollectionCount/Sequence, not the Array facade or ArrayInput.
The source Array producer remains value-v1; this gate does not certify the full
language Array carrier migration or the remaining 53-module objective.

`check_stdlib_array_scalar_read.py` validates the four checked I64/U64/bool/F64
Array read consumers. Native reads validate the sealed ARRAY, BUSY state,
logical identities and canonical physical descriptor before copying one slot;
wire reads keep exact tag semantics. Both success paths allocate and box
nothing. The standalone leaf ABI header needs no XRT/Sequence dependencies.
`--language --public-directory <current-source>` adds deterministic C/IR,
pre-output metadata/outcome corruption refusal, strict O0/O2, JIT/AOT, normal
module lifetime and actual generated functions reading native storage. It also
checks loop snapshot cleanup after a failed item projection. Linux sanitizer
instruments the selected standalone native closure; shared/language lanes
instrument host/generated C only. Array/Stack parents freeze and invoke it.
Read-only artifact selection requires ScalarRead/Sequence, not ArrayInput,
Array facade or CollectionCount. This is not a full Array carrier migration or
an allocation-prefix/OOM proof for source construction.

The same gate's `--boundaries` mode verifies direct owned string-slot reads and
consuming Array/index writes against both the native owner and explicit wire
values. It closes 12 native/wire allocation prefixes; `--language` adds four
complete generated-program prefixes, sync/continuation strict C/JIT/AOT, exact
NUL/Unicode lengths, independent copies, generated functions reading a real
native Array and pre-output IR corruption refusal. The Array/Stack parents
invoke it separately. It does not certify the remaining Array carrier cutover.

The gate's `--checked-iterator` mode checks the resident V2 wire cursor's
independent status/EOF outputs, latched failures and invalid/reentrant use.
`--language` adds pre-output IR mutations, strict C/JIT/AOT, continuation lifetime,
and real generated-function failure/finally cleanup with and without diagnostics.
Four actual allocation prefixes cover native cursor creation and complete sync
programs at O0/O2. Advance injection checks status, not actual cursor OOM.
Linux sanitizes the selected native closure; the shared runtime is uninstrumented.
Array/Stack parents invoke this mode.
The B96 native integration now reuses the native Sequence snapshot directly;
`--language` calls actual generated integer/text Array loops with exact IR IDs
and complete function-allocation prefixes. The separate
`check_stdlib_array_primitive_admission.py --iterator` mode checks eleven
independently linked scalar/text profiles, 66 create/first/second allocation
prefixes, BUSY/reentry/type refusal, NUL/nullable metadata, and 75 complete
native snapshot/current-value ownership graph transactions with finalizer retry
and native snapshot resurrection at O0/O2. Full selected Linux closures are
sanitized; `--shared` instruments the host only and does not prove pruning.
Array/Stack parents freeze and invoke the new mode. Future native acceptance
also includes projected language cursors (54 prefixes). Typed storage-only
cursors do not select the optional Value-projection component. Generic capture
does depend on the native-capable ValueIterator; artifact checks record that
real closure rather than claiming Sequence-free capture. Full source Array
construction/carrier cutover and whole 53-module acceptance remain pending.

`check_stdlib_sequence_publication.py` exercises the shared resident
creation/publication transaction and domain-preserving Array/Stack clone.
Five real profiles run 100 lifetime/ownership cycles and complete native
create/clone/push/batch/extract allocation-failure prefixes at O0/O2.
Malformed policies remain caller-owned; valid owned policies are consumed
on both paths. Single and batch Stack writes check the actual target domain
before allocation; clone metadata survives retirement of its source owner.
XRT push/append roll back count/content, not necessarily grown capacity.
Linux standalone sanitizes the selected native implementation; `--shared`
uses the real product and sanitizes host code only.

`check_stdlib_sequence_factories.py` builds nine construction-only actual
native closures independently at O0/O2, checking symbol selection and 100
owned-policy publication/clone cycles. Nested construction also selects its
actual child factory to capture the full owned schema. They exclude Array/Stack
facades, unrelated factories and `xrtTypedStack` algorithms. Linux `--sanitize` instruments
the entire selected closure. Array/Stack parents freeze and invoke both gates.
These are native construction/domain contracts, not the full source Array
carrier switch, source Stack closed-recipe publication or 53-module acceptance.

`check_stdlib_sequence_schema_language.py` checks five actual programs with
deterministic typed/lowered IR and C, strict O0/O2, JIT/AOT and ten complete
calling-thread allocation prefixes. The resident nested factory consumes an
exemplar and owns only its recursive admission metadata, not a child storage
snapshot. The native domain gate additionally rejects same-layout wrong
policies/grandchild domains and tests 64-deep independent metadata, BUSY,
foreign/unprofiled exemplars, cyclic owners and complete constructor OOM.
The old layout-only nested factory is absent from emitted C/native exports.
Linux language sanitizers cover host/generated C only; native sanitizers cover
the entire selected closure. These checks are not the source Array cutover.

`check_stdlib_collection_admission.py --stacks` checks seven source fixtures:
the seven direct Stack recipe families, nested Stack owners, default class
fields, nullable C widths and construction-only owners. IR dumps must match
the exact factory call and nominal set in deterministic C; mutated recipe,
schema, payload, transfer and unrelated metadata fail before C/header output.
The rich fixture closes every O0/O2 language allocation prefix. Strict C,
JIT and AOT execute the real runtime. Linux `--sanitize` instruments generated
C and host code, not shared libraries. Wire Array children fail before C output.
The artifact-runtime gate independently checks both construction-only native
plans: no Stack/Array facade or TypedStack algorithms, exact child descriptor.

The nine construction-only native factories now take an explicit ARRAY/STACK
role. Their gate exercises 100 direct publication/clone cycles per role,
owned-policy retirement, BUSY/error-transparent exact-tuple probes and invalid
roles; Linux standalone instruments the entire selected closure. The nested
Sequence gate covers 16 nullable/required child domains across both roles,
including same-ID published wrong tuples and complete allocation prefixes.
These do not complete source Array migration, pending element domains,
nullable generic-resource member/unwrap semantics or the 53-module goal.

`check_stdlib_collection_admission.py --nullable-resources` verifies flow-observed
Stack receivers, invariant generic resource casts, identity/null/lift/checked
unwrap and producer-based ownership. It covers aliases, guarded storage copies,
nested Stack owners, exact NUL text/bytes, narrow scalar boundaries, closures
and fresh/projected Futures. Five semantic refusals preserve null guards and
linear Future copy restrictions. Cast/effect, receiver and wrap/unwrap mutations
must fail before C/header output. O0/O2, JIT and AOT run the real runtime;
the non-threaded resource/value fixtures close every allocation prefix. Future
normal runs include module retirement, but do not claim worker-thread OOM
injection. Linux sanitizes generated C/host only, not shared libraries. Stack
parent gates include this mode. Native artifact closure checks are independent;
this batch does not complete source Array migration or the 53-module goal.

`check_stdlib_fixed_stack.py` checks the ordinary generic `FixedStack<T>` facade,
canonical repeated product/nullable types, template-only dependent intrinsics
and exact concrete Stack ABI. Mutated admission/result/payload/effect/type rows
must be refused before C/header output. Three actual language programs run
strict O0/O2, JIT/AOT and six complete allocation-prefix sweeps with module
finalization twice. Windows requires a staged current-source public driver;
Linux supports generated-C/host sanitizer flags, not shared-runtime coverage.
Stack parent gates include the new gate. Independent native artifact validation
is separate; the source Array migration and the whole 53-module goal remain open.

`check_stdlib_array_value_read.py` verifies owned strict/safe/dynamic-key reads:
exact XLIR result/input ownership, NULL failure vs canonical null, immediate
error CFG, mutation rejection before C/header output, deterministic C/IR,
strict O0/O2 and JIT/AOT. The real generated native-char caller uses function
and TypeIds extracted from verified IR, checks complete allocation prefixes
and exactly-once finally. Module probes check retirement and double finalization.
`check_stdlib_array_primitive_admission.py --reads` checks eleven real resident
profiles with native/wire ownership, reentry, converter refusal, precise keys
and complete OOM prefixes. Standalone Linux sanitizes the native closure;
shared tests instrument hosts only. Array/Stack parents include these gates.
This boundary batch does not complete Array carrier migration or the 53-module goal.


`check_resolution_report.py --compiler <独立工具链>/xl.exe --gcc <MinGW GCC>` 严格编译原生宿主并执行真实 CLI，验证 xlang 导入候选和 XLANG_PACKAGE_PATH 首次观察、变化拒绝、Unicode/容量与旧 JSON 合同。配合来源报告和覆盖层质量门使用；Python 仅驱动验收。

- `tools/check_c_bridge.py` / `test/cases/c_bridge_host.c`：真实同次来源核验和 XLIR C ABI 声明、覆盖刷新、失败清空、DLL 上下文隔离及原生混编执行；见 [桥接查询合同](../docs/IDE原生C声明桥接接口.md)。

- `tools/check_c_bridge_environment.py` / `test/cases/c_bridge_environment_host.c`：同次 TCC 配置访问器、准确资源解包/字节/摘要、覆盖优先级、容量拒绝、真实 Clang C 分析及混编运行，见 [桥接接口](../docs/IDE原生C声明桥接接口.md)。

- `check_stdlib_set_keys.py`：严格 C O0/O2 的驻留 Set Eq/Hash 能力，精确文本/bytes/null、可变引用身份与 COW 修改、Future 身份、checked 无诊断失败、无内容回调、完整 OOM 前缀与真实实现变异。不是语言 Set/Dict carrier 或发布总验收。
- `sync_xruntime_typed_set.py`：仅同步精确供应方基线的 typed_set 公共和实现段，并重建快照元数据、符号与能力矩阵；不迁移 Core 时间 ABI。

- `check_stdlib_set_native.py`：真实 typed Set owner 与驻留完整域投影，严格 C O0/O2、精确基本／nullable／原生宽度、集合代数、boxed 方法、快照、循环拥有图、Future、首错和清理边界、11 条 raw-slot 与 17 条 boxed 完整 OOM 前缀及八个已编译实现变异；可选 Linux ASan/UBSan。不是语言 carrier 或发布总验收。

- `check_stdlib_set_recipes.py`：真实源码的统一 List/Set 值域与独立键合同，21 项每配方变异、零部分输出/依赖计划拒绝、严格 C O0/O2、完整 OOM 与作用域进入失败前缀；独立目标工厂不启用语言 Set 入口。

- `check_stdlib_set_schema.py`：真实驻留 Set 引用域，四种父容器、64/65 层混合深度、精确逻辑域、nullable 默认、消费输入和作用域失败；严格 O0/O2、五条完整分配失败前缀及三个已编译错误实现，可选 Linux ASan/UBSan。

- `check_stdlib_set_consumers.py` 和 `check_stdlib_set_iteration_source.py`：真实 Set 通用消费者与混合图，实际生成的静态及 erased foreach、按需 C 闭包与失败前缀；Set 工厂、导入和恢复仍待迁移。

- `check_stdlib_set_source.py` 和 `check_stdlib_set_source_native.py`：真实源码的原生 Set 工厂、静态方法、集合代数及错误边、checked 导入、JSON/XLON 恢复；独立 O0/O2 按需闭包、完整 OOM 与无诊断作用域拒绝前缀、IR 损坏和实际实现变异；可选 Linux ASan/UBSan，不代表发布 DLL 或完整 53 模块验收。

- `check_stdlib_dict_native.py`：真实 XRT typed_dict 驻留底座，精确文本键、完整值域、独立快照、拥有型输出与重叠拒绝、重复／自引用及 Future 边、checked 退役和边界失败；O0/O2 各 14 条完整分配失败前缀、四个已编译破坏实现拒绝，可选 Linux ASan/UBSan。不是语言 Dict 载体、宿主卸载或发布总验收。

- `check_stdlib_channel_native.py`：复用 XRT 缓冲／会合 channel 的常驻拥有值底座，精确状态与 nullable presence、独立准入、空结果槽、操作 pin、循环图退役、首错与并发关闭；双端严格 O0/O2、完整分配失败前缀和四个已编译错误实现，Linux 独立闭包可选 ASan/UBSan。不是公开 Channel／WaitQueue 接线、发布 DLL 或全部 53 模块验收。

`runtime_sources.py` reads the shared physical runtime translation units from `runtime_dll.rsp.in`; Linux release builds consume this list, including source bundles, instead of maintaining a second list.

`check_foreign_bridges.ps1` verifies shared C resource ownership and native data snapshots, including allocation failures and JIT/AOT cleanup.

`check_extern_owned_string.py` 验证自有 C 字符串接管及 C 可变参数文本；`check_extern_owned_string_public.py` 使用源码运行时回执，将真实公开头文件消费者作为独立 C 翻译单元编译，覆盖可空、多返回值及 OOM 生命周期。

`check_tls_resume_peer_source.py` 以完整源码驱动器验收正常内存握手／恢复、当前
CRL 和附加谓词、显式补链和缺链分流、IR／C／JIT／module／独立 AOT 与基础
凭据裁剪。`check_tls_resume_peer_runtime.py` 验收实际 sealed Certificate 数组
捕获、短／堆视图、独立输出和 256 个导入回滚位置；不代替普通产品或 TLS 总验收。

`check_crypto_advanced_runtime.py` 验收实际 AES／Poly1305 驻留 ABI、创建线程、
拥有回滚与每配置 192 个 OOM 前缀；`check_crypto_advanced_source.py` 使用完整
源码 cohort 覆盖 IR／C／JIT／module／独立 AOT、最小裁剪与精确语义负例。
`check_crypto_advanced_evidence.py` 独立重算输入／对象／日志／产物哈希；只验证
正常离线材料，不代替普通发布产品、密码学安全审计或五组联合封板。

## Embedded Delivery Checks

`stage_runtime_headers.py` mirrors both file and directory rows through the
shipping VFS resolver, verifies bytes and records header/input hashes. Linux
contract gates use this private mirror instead of modifying the public SDK.
`check_compiled_packages_linux.py --public-directory ... --source-only` also
compiles the actual emitted TCC bridge with GCC O0/O2 sanitizers and exercises
argument copying, allocation failures and resident resource retirement. The
released TCC core and TCC-generated machine code are not sanitizer-instrumented.

## 基础九组的普通产品验收

`python tools/check_stdlib_foundation.py --root <同次普通构建的demo6> --out <新证据目录> --jobs 2`
验证系统查询、显式 memory、对象拥有组及核心类型/复制/调用/容器合同，
批量收集错误，含 JIT/模块/独立 AOT、严格 C、堆账本/逻辑 OOM 和裁剪。
`--driver` 为开发快速门，不能计为普通产品验收。

`generate_stdlib_reference.py` 从实际编译的声明登记表生成函数／常量参考，`check_stdlib_coverage.ps1` 调用 `--check` 检查同步。使用构建时的 GCC，不初始化语言运行时。

`check_release_version.py` 校验产品版本、独立 ABI 版本、CLI、双 DLL／SO 导出、Windows VERSIONINFO 和 source-free C SDK 编译链接，由 `00_static_smoke.bat` 接线。

`check_release_runtime.py` 验证 C99 长格式化、`os.args()` 的 Unicode／空参数、JIT/AOT 和双库的 80 个真实分配失败前缀及零净分配；Linux 另拒绝无效 UTF-8 参数。它由静态与 CLI 冒烟套件接线。

`check_release_native_owners.py` 是独立发布门禁：核验 17 种原生类的真实 lowered IR 拥有合同，执行四类全局对象的 AOT 退出和复合异步文件的 JIT/AOT，并通过双 DLL／SO 的公开 SDK 对照异步文件自动／显式关闭和有界 checked drain。它接入 `rc0_guard.ps1`，发现缺失合同或清理未完成时返回失败，不豁免已知问题；不代表全部原生类的逐入口验收。

`check_stdlib_vfs.ps1 -OnlyFixture <用例名数组>` 可选择正例进行定点复验；驻留生命周期、十个 ABI 负例和六个公开示例仍照常运行。各用例失败会收集后统一报告，不把局部复验标为全套通过。

`check_release_delivery.py` 将普通产品和公开 SDK 复制到隔离目录，清除继承的工具链覆盖变量，从空工作目录验证 C、嵌套 xlang 编译的 JIT/AOT，以及双库的公开 C 宿主；保留输入哈希和逐阶段日志。它不复制仓库源码树，不访问网络，接入 `rc0_guard.ps1`。

### Native contract catalog storage

- `generate_ir_contract_catalog.py` evaluates the authoritative C declarations in `src/ir/xl6_ir_direct_bridge_declarations.inc`, using `xl6_ir_direct_bridge_fields.inc` as the single field schema. It retains C enumerator names for runtime bridge kinds so adding a filesystem operation cannot shift the stored bridge identities. It interns exact parameter sequences and detail records into `xl6_ir_direct_bridge_data.inc`; both platform builds regenerate it. `--check` rejects stale generated data.
- `check_ir_contract_catalog.py --root . --directory build/test/ir-contract-catalog` compiles an exhaustive comparison against every original declaration, including all parameter slots, strings and enum identities. It also verifies that real parameter/result mutations are rejected. This gate is wired into `00_static_smoke.bat` and `rc0_guard.ps1`.
- `check_builtin_catalog.py --root . --out <fresh-directory> --cc <compiler> --pack-tool <packer>` verifies indexed VFS catalog reads, aliases, NUL bytes, cache eviction, seeking and two generations of nested serialization. Catalog v3 changes internal storage only; public read APIs retain their signatures.

`precompile_builtin.py --native-cc <gcc>` uses ordinary Linux ELF with `-O2 -fPIC`, records the native compiler/system headers in cache identities, and keeps TCC preprocessing and linking. Windows rejects this option and retains its TCC ELF producer. Release size/performance results and their limits are documented in [O2 delivery optimization](../docs/delivery-size-o2-20261030.md).

`check_xlang_static_archive.py --xl <candidate-xl> --out <fresh-dir>` 验证 xlang 静态库和 GCC 二进制输入的跨包混编，执行 JIT 与 AOT 消费程序，并检查构建输入回执、纯 LTO 和 thin archive 诊断。

`check_xlang_project_gc.py --xl <candidate-xl> --out <fresh-dir>` 验证静态库默认分节、跨 xlang 与 GCC 归档和对象的链接裁剪、项目配置与命令行、共享库导出以及最终产物执行。


### Performance profiling

Run `python tools/check_profiler.py` for AOT, JIT, module retirement, measurement and export checks. Windows runs the same suite through `check_profiler.ps1`. Run `python ide/tools/check_profiler.py` against a matched Windows GUI for the bounded profile workflow. Measure local overhead with `python tools/profile_benchmark.py --runs 5`. See the [profiling guide](../docs/xlang-profile.md).
