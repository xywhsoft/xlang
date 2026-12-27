# FreeType

`freetype.open(path, index=0)` opens a file-backed face. Use `setPixelSize`,
`glyphIndex` and `render` to rasterize grayscale glyphs. The returned pixels
are packed top to bottom and remain valid after further renders or after
closing the face. Advance is in 26.6 pixel units. Use a face on one thread at a time.

### Selecting names and outlines when opening a font

[font_menu.xl](examples/font_menu.xl) compares the labels that an OpenType
font offers a typographic menu and a legacy picker. Point `XLANG_FONT_FIXTURE`
at the packaged font or a local font, set `XLANG_FONT_REPORT=1`, and run
`xl run examples/font_menu.xl`. Both labels can be identical, for example
when the font contains only the older names.

Use `library.openFace(path, index, options)`, `library.openFace(data, index, options)`
or `library.openStream(length, reader, closer, index, options)`. The default
mask of zero preserves FreeType's normal selection. Combine these package
flags with `|`. They apply only to the new face.

| Option | FreeType open parameter | Effect |
| --- | --- | --- |
| `IGNORE_TYPOGRAPHIC_FAMILY` | `FT_PARAM_TAG_IGNORE_TYPOGRAPHIC_FAMILY` | Skip name ID 16. |
| `IGNORE_TYPOGRAPHIC_SUBFAMILY` | `FT_PARAM_TAG_IGNORE_TYPOGRAPHIC_SUBFAMILY` | Skip name ID 17. |
| `IGNORE_SBIX` | `FT_PARAM_TAG_IGNORE_SBIX` | Ignore the sbix strikes, allowing access to outlines if present. |

FreeType still chooses names according to the font's other records and flags.
To switch between bitmap strikes and outlines, reopen the font with a new
mask. Unknown bits return `FT_Err_Invalid_Argument` and a null face. For a
stream this happens before taking ownership of either callback. No closer
runs on that path.

### Supplying glyphs on demand

[receipt_width.xl](examples/receipt_width.xl) sets the advance of each
letter of a cashier code to 640 font units. It checks the resulting width
of `AVA` with `FT_LOAD_NO_SCALE`. Use `Library.openIncremental(path, provider)`
or pass font bytes in place of the path. The face keeps the library and the
provider alive until it closes. The original font still supplies its header,
character map and other tables. Pass the usual face index and options by name.

The provider takes one `IncrementalRequest`, valid only during the callback.
Return zero for success or a FreeType error code. Avoid calls back into the
same library or its faces while a provider is running.

* For `GLYPH_REQUEST_DATA`, call `supply(data, offset, count)` once. It copies
  a complete glyph, which may have length zero. Composite glyphs can hold
  multiple independent copies at the same time. If the callback fails,
  the binding frees its copy immediately.
* For `GLYPH_RELEASE_DATA`, `glyphIndex()` and `length()` identify the copy
  being released. FreeType cannot return an error from its release hook.
  Use `face.takeIncrementalError()` after a load to read and clear the first
  pending provider error, including one from a release hook.
* With `metrics=true`, the driver may send `GLYPH_REQUEST_METRICS`. Inspect
  `vertical()` and the `INCREMENTAL_*` fields with `metric(field)`. To override
  the metrics, call `setMetrics(x, y, advance, advanceV)` in font units.
  Returning success without calling it keeps the driver's values.

`TrueTypeGlyphs(face)` copies the source's `loca` and `glyf` tables, so the
source face can close before loading the first glyph. It handles both short
and long offsets and validates the requested slice before copying. Other
formats, including CFF, need a provider for their own glyph representation.
Support for the incremental interface depends on the FreeType build and driver.

### Reading a font from an asset file

[font_slice.xl](examples/font_slice.xl) renders a label from a range of a file.
Set `XLANG_FONT_FIXTURE` to a TrueType font and run `xl run examples/font_slice.xl`.
For a packaged asset, pass its starting byte offset and byte length to `renderLabel`.
The sample checks the bounds before seeking. It reads one requested block at a time.

- `Library.openStream(length, reader, closer, index=0)` returns a FreeType status
  and an optional face. Use a nonzero `c_ulong` length and a nonnegative face index.
  Both callbacks are required. The reader takes the same scoped `AttachmentRead`
  as `Face.attachStream`. Its offset is absolute within the font. A count of zero
  tests a seek. Return zero for success. Write at most the requested count and
  stay within the declared length. A short read returns the actual byte count.
- The callbacks remain valid for lazy table and glyph reads after open.
  A face retains its library even after `Library.close()`. Keep the source
  available until the closer runs. Close the face explicitly. Once both callbacks
  are retained, the closer runs once, including on a failed font open.
  Validation and failure to retain either callback leave cleanup to the caller.
  The sample also checks the file handle in `finally` for this case.
- A nonzero reader return stops subsequent reads. `Face.streamError()` keeps
  that code even if the driver reports a different glyph error. Reopen the face
  to retry. Exceptions propagate at the callback boundary. Avoid calling into the
  same library and its faces from a callback. Do not retain a read request, use
  the same face concurrently, or capture the face in its own callbacks.

## Choosing a glyph source

[Label preview](examples/glyph_source.xl) looks for an embedded sbix strike
at exactly 16 pixels per em. FreeType reports `Strike.yPpem` in 26.6 units.
When a foreground overlay is required, the preview renders just the outline.
It reopens the font with `IGNORE_SBIX` and loads the outline with
`FT_LOAD_NO_BITMAP`. Run it with the packaged `XLANG_FONT_FIXTURE` to see
`A outline at 16 px`. Fonts that require compositing need a renderer for
the second layer.

`face.info()` snapshots the current face flags and face index. Its predicate
methods still work after closing the face and library. Read a fresh snapshot
after changing variation coordinates or selecting an instance.

| Query | Methods on `FaceInfo` |
| --- | --- |
| Layout | `hasHorizontal()`, `hasVertical()`, `hasKerning()`, `isFixedWidth()` |
| Outline and bitmap sources | `isScalable()`, `hasFixedSizes()`, `hasColor()`, `hasSvg()`, `hasSbix()`, `hasSbixOverlay()` |
| Format and naming | `isSfnt()`, `isCidKeyed()`, `hasGlyphNames()`, `isTricky()` |
| Font variations | `hasMultipleMasters()`, `isNamedInstance()`, `isVariation()` |
| Deprecated macro | `hasFastGlyphs()` always returns false, like `FT_HAS_FAST_GLYPHS` |

The named instance check tests bits 16 through 30 of the face index.
The other active predicates inspect individual flag bits. Color support
on a face does not guarantee a bitmap for every character. After loading
a glyph, check the slot format and pixel mode. The sbix test decodes a
2 by 2 PNG, checks premultiplied BGRA including transparent pixels and
reads a second glyph that refers to the same image. The naming test
varies the OS/2 WWS bit while keeping separate weight, width and slope
names in the font.

## Font discovery and fallback

`fontDirectories()` lists candidate directories for the compiled target.
`findFont("NotoSansCJK-Regular.ttc")` searches those directories by file name
and returns a path or null. This is a nonrecursive search. Bundle a font when
the application needs consistent coverage across devices.

`selectFace(faces, scalar)` returns the first open face in caller order with
a nonzero glyph index, or null for an uncovered character. The caller retains
ownership of every face. Size each face before rendering. This helper handles
one Unicode scalar at a time. It does not perform shaping or cluster layout.

`Face.render` also expands monochrome strikes to packed 8-bit coverage values
(0 or 255). The [fallback test](test/fallback.xl) uses in-memory Latin and
Han bitmap fonts, so it needs no installed system fonts.

`openMemory(bytes, index=0)` copies the font into storage owned by the face.
The source bytes can be released immediately. Close a face explicitly or
let its destructor release both the native face and its font storage.

`info`, `charmap`, `activeCharmap`, `strike`, `sizeMetrics` and
`glyphMetrics` return snapshots that can outlive the face. Font-wide
scalable metrics in `info` are in font units. Size metrics use 26.6 pixels
except for the ppem and 16.16 scale fields. Glyph metrics after a successful
load use 26.6 pixels, or font units when loaded with `FT_LOAD_NO_SCALE`.

Use `selectCharmap` to select an encoding or `setCharmap` to select a map
by its index on the same face. `charIndex`, `firstChar` and `nextChar`
take or return native character codes in the selected encoding. Iteration
ends at glyph index zero. A character code of zero can map to a glyph.

`setPixelSizes`, `setCharSize`, `requestSize`, `selectSize`, `loadChar`,
`loadGlyph`, `selectCharmap` and `setCharmap` return native FreeType status
codes. `kerning` returns the status and both components of the native
vector. Size requests and kerning take the units of the chosen FreeType
request or kerning mode. The simpler `setPixelSize`, `glyphIndex` and
`render` methods provide the original Unicode and grayscale workflow.

`loadGlyph` and `loadChar` replace the face's glyph slot. Read its
current format and advance through `glyphSlot`. `renderGlyph` accepts
the six native render modes. `glyphBitmap` returns a copied bitmap when
the slot contains one. A bitmap preserves FreeType's physical width,
row count, signed pitch, pixel mode and row padding. `pixels` uses
the native storage order. The first logical row starts at offset
`(rows - 1) * abs(pitch)` when pitch is negative, or at zero otherwise.
LCD dimensions count physical samples. BGRA bytes are premultiplied.

`getGlyph` takes a glyph out of the slot as an independent image.
`newGlyph` creates an empty image in a supported format. Both return
the native status and a nullable `GlyphImage`. Images support copying,
transforms, translation and control boxes. `toBitmap` returns another
image. `convertToBitmap` replaces the current image on success.
The image advance is 16.16 fixed point. Transform matrices use 16.16
fixed point and translation and bitmap origins use 26.6 coordinates.
Control boxes use the units selected by `FT_GLYPH_BBOX_*`.

Close images with `close`. They can still be used after the face is
closed, and a bitmap snapshot can outlive its image. The face and its
images share one native library and must be used from one thread at a
time. The library is released after the last owner closes.

On an outline image, `outlineInfo` reports the point count, contour
count and flags. `outlinePoint`, `outlineTag` and `contourEnd` use zero-based
indices and return native values. `curveTag` interprets a raw point tag
using the packaged SDK's `FT_CURVE_TAG` rules. `outlineBounds` computes the
curve extrema, while `outlineControlBox` includes the control points.
The outline-specific translation and transform operate only on the
contours and preserve the glyph's advance. `emboldenOutline`,
`reverseOutline` and `copyOutlineTo` also act on the outline directly.

`replaceOutline` accepts a point array, one raw tag per point and the
inclusive endpoint index of each contour. It validates the replacement
before discarding any existing outline. FreeType manages the storage,
so callers omit `FT_OUTLINE_OWNER` when setting outline flags.

`decompose` calls the supplied move, line, quadratic and cubic callbacks
synchronously, passing coordinates by value. A callback's nonzero integer
stops traversal and is returned. The optional `shift` and `delta` use the
native coordinate formula `(coordinate * 2^shift) - delta`. Coordinates
that cannot safely participate in native signed midpoint arithmetic return
an invalid-argument status. Callbacks may inspect or traverse the same
outline again. Closing or editing the active glyph raises a checked error.

`getOutlineBitmap` and `renderOutlineBitmap` write into an initialized
`Buffer`. Set its length before calling and zero the pixel bytes for a
fresh raster. A zero pitch selects packed rows. Positive pitch stores
rows top to bottom, and negative pitch stores them bottom to top.
Grayscale needs one byte per pixel and monochrome packs eight pixels per
byte, most significant bit first. The Buffer must include the written
bytes of the final row. Rasterization preserves its length and leaves
row padding alone. A zero width or height has no pixel output.

`getOutlineBitmap` accepts `MONO`, `GRAY`, `LCD` and `LCD_V` as native
target modes. The outline raster uses grayscale coverage for the last
three. `renderOutlineBitmap` uses the `FT_RASTER_FLAG_AA` bit to select
grayscale and defaults to it. Use `FT_RASTER_FLAG_DEFAULT` for one-bit
output. Use `renderGlyph(FT_RENDER_MODE_SDF)` for signed distance fields.

`renderOutlineSpans` delivers grayscale coverage batches synchronously.
The optional `GlyphBox` is a half-open clipping rectangle in integer
pixels. Rendering is limited to its intersection with the drawable
outline bounds. The callback receives an upward `y` coordinate and a view
valid for that callback. `spans.at(index)` copies a span with `x`, `len`,
and `coverage` in the range 0–255. The `x` field is widened to `c_int`
using the packaged FreeType version's signedness. Call `spanXIsSigned()`
to distinguish the two layouts. Keep the copied span if it is needed later.
The active glyph is protected from editing or closing during the visitor.

`newStroker()` creates a stroker with its own FreeType library. The
`Face.newStroker()` form shares the face's library and remains usable
after the face closes. Both return the native status and a nullable
`Stroker`. Call `close` to release the stroker. Glyphs obtained from it
remain usable until their own `close`.

`Stroker.set` takes a radius in the outline's coordinate units, a
`FT_STROKER_LINECAP_*` cap, a `FT_STROKER_LINEJOIN_*` join and a 16.16
fixed-point miter limit. `parseOutline` takes an outline glyph and an
optional flag to treat its subpaths as open. For incremental drawing,
call `beginSubPath`, add lines, quadratic curves or cubic curves with
`lineTo`, `conicTo` or `cubicTo`, then call `endSubPath`. Multiple
completed subpaths accumulate until `rewind`, `set`, or another
`parseOutline`. A stroke error during path construction requires a
reset before the next incremental subpath. End the active subpath before
reading counts or exporting.

`counts` and `borderCounts` return the native status, point count and
contour count. `exportGlyph` and `exportBorderGlyph` create owned
outline images. `exportTo` and `exportBorderTo` append to an existing
outline glyph and preserve its previous contents on allocation failure.
Border numbers follow FreeType's left and right constants. Use the
source glyph's `outlineInsideBorder` and `outlineOutsideBorder` to
interpret them for its winding.

`stroke` and `strokeBorder` return a new glyph and replace the
stroker's current path. `strokeInPlace` and `strokeBorderInPlace`
replace the input glyph on success. Both border operations take a Boolean
to select the inside border. The stroker and its associated glyph
operations follow the same single-thread use as faces.

`newBitmap()` allocates a mutable `Bitmap` with its own FreeType
library. `Face.newBitmap()` shares the face's library. Both return a raw
FreeType status and a nullable bitmap. `Face.copyGlyphBitmap()` and
`GlyphImage.copyBitmap()` make independent copies from rendered glyphs.
These bitmaps remain usable after their source closes. `snapshot()`
returns a `GlyphBitmap` with its own bytes. Call `close()` to release the
native bitmap and `reset()` to release its pixels and reuse the object.

`replace(layout, pixels)` takes `BitmapLayout` fields and bytes in
native storage order. Include the padded bytes of each row. Positive
pitch stores the top row first and negative pitch stores the bottom row
first. `layout()` returns the current geometry, grayscale count, pixel
mode and reserved palette mode. `hasPalette()` reports whether the
reserved native palette pointer is present.

`copyTo` copies the source into an existing bitmap. `convertTo` converts
it to 8-bit grayscale and aligns the stride in bytes. Conversion clears
the unused bytes of each row. Use `setFlow` on an empty destination to
choose the row order for the next copy, conversion or blend.
`embolden` accepts horizontal and vertical strength in 26.6 pixels.
`Face.ownGlyphBitmap()` asks FreeType to obtain ownership of the current
slot buffer. `Face.emboldenGlyphBitmap()` acquires that ownership before
editing the slot.

`blendTo(target, sourceOffset, targetOffset, color)` composites using a
`BitmapColor` with blue, green, red and alpha channels. Offsets locate
the upper-left corner in 26.6 coordinates. The destination must be empty
or premultiplied BGRA. The operation returns the status and the resulting
destination offset. Populated inputs use the same row order. The bridge
normalizes bottom-up rows for the native blend and restores the requested
order in the output.

`Face.paletteData()` returns a FreeType status and CPAL metadata with
palette and entry counts, optional labels and native flags. An absent
metadata array yields `null`. The OpenType name ID `0xFFFF` remains
available as a numeric sentinel. Use `selectPalette` before reading or
changing colors with `paletteColor` and `setPaletteColor`.
`setPaletteForegroundColor` sets the color for foreground entries.
The pinned FreeType releases expose palette flags as a sequence of
16-bit values and keep edits when reselecting the current index. Switch
to another palette and back to reload the original colors.

`colorGlyphLayers(glyphIndex)` walks COLR v0 glyph and palette indices.
`colorGlyphPaint(glyphIndex)` returns a COLR v1 paint reference.
Call `paint()` and use its format to select a typed payload. Transform,
composite and glyph payloads provide their child paint references.
Gradient payloads provide extend mode and independently iterable color
stops. Paint references, gradient stops and layer iterators retain the
face and check that it is still open before accessing native font data.

Paint geometry uses the fixed-point units from FreeType. The default
lookup returns the unscaled paint graph. Pass
`FT_COLOR_INCLUDE_ROOT_TRANSFORM` to include the current face scale
and transform. `colorGlyphClipBox` returns four corners in scaled 26.6
coordinates. Missing roots, clip boxes, and finished iterators yield
`null`, matching FreeType's Boolean result. Color paint data is ready
for traversal by an application renderer.

`Face.variations()` returns a native status and a descriptor with axis,
design and named-instance counts. Use zero-based axis indices and
one-based named-instance indices. `axis` copies the axis name, tag,
name-table ID and coordinate bounds. `axisFlags` reports the native
status and flags, including `FT_VAR_AXIS_FLAG_HIDDEN`. A named instance
provides its design coordinates and both native name IDs.

`defaultNamedInstance()` reports the index chosen by FreeType.
`setNamedInstance(index)` selects a preset and index zero clears the
selection. `setVariationDesignCoordinates` and
`setVariationBlendCoordinates` take 16.16 values. Their getters accept
the requested length, return a native status and expose coordinates
through `VariationValues.at(index)`. Empty arrays use FreeType's reset
path. The tested OpenType fixture returns to its font defaults when
resetting design coordinates after an explicit variation.

`multiMaster()` reads legacy Adobe Type 1 Multiple Master metadata.
`setMMDesignCoordinates` takes integer design units.
`setMMBlendCoordinates` and `setMMWeightVector` take 16.16 values.
`mmWeightVector(capacity)` returns the native status, the required or
written count and the values. On success the returned vector preserves
the requested capacity and FreeType's zero padding.

Call `close()` on a `Variations` descriptor or `VariationValues`
when finished. The descriptor retains the native library and its
counts, axis flags and named coordinates can still be read after the
face closes. Fetch axis names while the face is open. Type 1 names can
borrow the source face's memory. Coordinate vectors and copied axis
values have an independent lifetime.

`Face.sfntNameCount()` counts the FreeType name records.
`sfntName(index)` returns the status, native platform, encoding,
language and name IDs, and a byte snapshot. Resolve an axis or named
instance's name-table ID by matching `nameId` while enumerating the
records. `sfntLanguageTag(languageId)` returns the original language-tag
bytes for a version 1 name table. FreeType supplies the status for
missing or unsupported tags. The pinned backends reject language ID
`0x8000` for this lookup. Keep the encoding ID with the name bytes
so the application can decode them. The bytes preserve embedded NULs
and remain available after the face closes.

`sfntTableCount()` and `sfntTableInfo(index)` enumerate the SFNT table
directory. `sfntTableSize(tag)` reports the size for a four-byte tag.
Use `TTAG_*` constants or `sfntTag` to create tags. Tag 0 addresses the
font file and tag 1 addresses the selected face's table directory.
`loadSfntTable(tag, offset)` reads through the end of the selected
range. Supplying a third argument reads an explicit byte count.
`readSfntTableInto(tag, offset, buffer, count)` writes into the existing
logical Buffer length. All offsets and counts are in bytes.

The seven parsed `sfnt*` accessors return snapshots of FreeType's
native table values. `hasSfntTable` takes a `FT_SFNT_*` selector for
these parsed tables. The horizontal and vertical metrics snapshots
provide presence flags for the two native internal pointers.
The SFNT constant catalog also provides `TT_PLATFORM_*`, encoding,
language, name IDs and Unicode range flags.

`CacheManager.open(requester, maxFaces, maxSizes, maxBytes)` creates a
FreeType cache manager. Zero limits select the native defaults. The
requester receives the client key from `createFaceId(key)` and a
callback-scoped `CacheRequest`. Return `request.openMemory(font, index)`
to supply the face. The cache owns a copy of those bytes until FreeType
closes the face. A requester can read a file or supply bytes from
another source. It can return a FreeType error, or raise a language
error which the lookup delivers to its caller. Run operations on each
manager serially. Closing or reentering an active manager from its own
requester is rejected.

Each face ID is a stable identity associated with one manager. The
client key is passed to its requester, and multiple IDs may carry the
same key. `info()` snapshots the selected face and `size()` snapshots a
FreeType size. `CacheScaler` selects pixel dimensions, or 26.6 point
dimensions with horizontal and vertical DPI. `CacheImageType` selects
pixel dimensions and load flags. `matches` follows
`FTC_IMAGE_TYPE_COMPARE`, which compares face ID, width and flags.

A manager creates `CMapCache`, `ImageCache` and `SBitCache` children.
`CMapCache.lookup` takes a charmap index and a 32-bit character code.
Index −1 selects the face's default charmap. A missing result returns
zero. Both glyph caches accept either an image type or a scaler.
`CachedGlyph` exposes format, advance and control bounds. Its `copy()`
returns an independent, editable `GlyphImage`. `CachedBitmap` exposes
the native signed metrics, format, dimensions and buffer presence.
`pixels()` copies the original bytes, using the absolute pitch for
row storage. A missing native bitmap buffer gives empty bytes.

The glyph and bitmap results hold native cache references until
`close()` or destruction. Reset preserves referenced nodes while
clearing faces, sizes and eligible cache nodes. Invalidating a face
ID gives later lookups a fresh identity. An older version with live
references defers native removal until those references close. This
preserves the documented node lifetime with the two bundled backends,
whose physical face removal can otherwise dispose referenced nodes.
The bridge limits each face version to 32,766 live node handles to
keep FreeType's signed reference counter in range. Closing the
manager invalidates its cache views. Owned glyph and byte copies have
independent lifetimes.

Load an OpenType SVG outline with `FT_LOAD_COLOR | FT_LOAD_SVG_ONLY`.
`Face.svgDocument()` reads the current glyph slot and
`GlyphImage.svgDocument()` reads an independently owned glyph.
Both return the original document bytes, glyph index and range,
size metrics, em size, transform matrix and translation as a
snapshot. The bytes remain readable after the face or glyph closes.
`Face.transform()` and `Face.setTransform(matrix, delta)` use the
native 16.16 matrix and 26.6 translation.

`Library.open()` creates a shared FreeType library. Use `version()`,
`openFace(pathOrBytes, index)`, `newBitmap()`, `newStroker()` and
`openCache(requester, limits...)` on this library. Faces, caches,
owned glyphs, bitmaps and strokers keep their native library alive
until their own references are released. A closed `Library` handle
cannot create more resources. Use an external lock to serialize
operations on a shared library when multiple threads use it.

`Library.setSvgHooks(initialize, done, preset, render)` installs the
four OpenType SVG callbacks for shared faces and caches. Capture
renderer state in the callbacks. Initialization runs at the first
preset and can be retried after a failure. Cleanup runs once for each
initialized renderer on replacement, clearing or library destruction.
`Library.clearSvgHooks()` releases the installed callbacks.

The preset callback sees a scoped `SvgSlot`. Use
`SvgDocument.fromCallback(slot)` for the document and transform,
`metrics()` and `setMetrics()` for glyph metrics, and
`presetBitmap(width, rows, pitch, mode, left, top)` to set the layout.
Its second parameter reports whether FreeType expects immediate
rendering and metadata reuse. The render callback can query `bitmap()`,
write bounded pixel bytes with `writePixels(pixels, offset)`, then call
`finish(grays)`. The slot expires when the callback returns. A shared
face cannot be closed or mutated through ordinary methods while its
library is inside a renderer callback. Returning an error from a hook
fails the enclosing operation, and a language exception is delivered
to the caller by the retained-callback boundary.
For standalone SVG glyph conversion, the bridge releases the
temporary bitmap on FreeType 2.14 after FreeType copies the result.

Set `XLANG_FONT_FIXTURE` to the path of a TrueType font containing the Latin
letter A. Run `xl run examples/glyph.xl` to rasterize a glyph, or
`xl run test/integration.xl` to exercise sizing, errors and face lifetime.
Run `xl run examples/face.xl` to inspect and load a glyph from a memory face.
`test/face.xl` uses the staged OpenType fixture and a small bitmap font to
exercise charmap iteration, sizing, missing entries and snapshot lifetime.
Run `xl run examples/glyph_image.xl` for an image rendered after the face
is closed. `test/glyph_images.xl` checks the render modes, glyph copies,
transforms, in-place conversion and image and bitmap lifetimes.
`examples/outline.xl` walks a loaded glyph after its face closes.
`test/outline.xl` builds an outline containing quadratic and cubic curves
and verifies native callback arguments, early stops and reentry.
`test/memory_ownership.c` compiles alongside the native binding with
`calloc`, `malloc` and `free` redirected to `test_calloc`, `test_malloc`
and `test_free` in the binding translation unit. Pass the staged font
fixture as its only argument to exercise allocation failure and cleanup.
`test/outline_ownership.c` links the candidate bridge and FreeType. It
injects failures through a custom FreeType allocator and verifies that
failed replacements preserve the original outline and release temporaries.
`examples/raster.xl` renders an outline into a Buffer and visits its
coverage spans. `test/raster.xl` compares coverage against direct pixel
output and checks clipped and expired spans and undersized Buffers.
`test/raster_native.c` compares the bridge with direct C calls using the
same SDK, checking both pitch signs, packed output, clipping and canaries.
`examples/stroker.xl` expands a loaded glyph before rasterizing it.
`test/stroker.xl` exercises open and closed paths, cap and join styles,
border counts, accumulated output and the ownership of result glyphs.
`test/stroker_native.c` links the candidate bridge and native FreeType.
Pass the staged font fixture to compare outline points, tags and
contours against direct FreeType calls and check append size limits.
For native allocator fault injection, also compile the binding with
`-DFT_Init_FreeType=test_ft_init -DFT_Done_FreeType=test_ft_done`
and compile `test/memory_ownership.c` with
`-DXL_TEST_FREETYPE_ALLOCATOR`. The test checks that failed allocations
preserve the destination outline and that a failed path can be reset.
`examples/bitmap.xl` copies and colors a rendered glyph after closing its
face. `test/bitmap.xl` covers layout, slot ownership, reset, packed
conversion and bottom-up blending. `test/bitmap_native.c` compares
visible samples and metadata from all seven FreeType pixel formats
against direct C calls. Link `freetype_bitmap.c` and add
`-DXL_TEST_BITMAP_ALLOCATOR` to the allocator test to inject failures in
bitmap replacement, copy, conversion, emboldening and blending.
`examples/color.xl` reads a palette and a gradient. Set
`XLANG_COLOR_FONT_FIXTURE` to `test/fixtures/color_fixture.ttf`.
`test/color.xl` walks COLR v0 and v1 and checks face lifetime.
`test/color_native.c` compares all paint payloads and a changed
variable gradient against FreeType. Pass the color fixture first and
the regular TrueType fixture second.
`test/build_color_fixture.py` regenerates the synthetic color fixture
with `fonttools==4.63.0` and takes the output path as its argument.
`examples/variation.xl` selects a named instance and reads its design
coordinates. Set `XLANG_VAR_FONT_FIXTURE` to
`test/fixtures/variation_fixture.ttf` and `XLANG_MM_FONT_FIXTURE` to
`test/fixtures/master_fixture.pfa`. `test/variation.xl` covers both
formats, including changes to COLR stop alpha. `test/variation_native.c`
takes those two files and the regular TrueType fixture in that order.
`test/build_variation_fixtures.py` regenerates both fixtures with
`fonttools==4.63.0` and takes the output directory as its argument.
For allocator faults, compile `freetype_variation.c` with the allocation
redirects, link it into the allocator test, then define
`XL_TEST_VARIATION_ALLOCATOR` alongside `XL_TEST_FREETYPE_ALLOCATOR`
and pass the Multiple Master fixture as the second argument.
`examples/sfnt.xl` reads both the parsed header and its raw bytes.
Set `XLANG_SFNT_FONT_FIXTURE` and `XLANG_SFNT_TTC_FIXTURE` to
`test/fixtures/sfnt_fixture.ttf` and `test/fixtures/sfnt_collection.ttc`.
`test/sfnt.xl` checks the name payload, table bounds, parsed fields and
both TTC faces. `test/sfnt_native.c` takes those two paths and the
Type 1 fixture as arguments. For allocation and stream failures, link
the allocator test with `freetype_sfnt.c` compiled with
`-Dmalloc=test_malloc -Dfree=test_free`. Define
`XL_TEST_SFNT_ALLOCATOR` and pass the SFNT fixture after the other
enabled fixture arguments.

`test/build_sfnt_fixtures.py` recreates both SFNT fixtures with
`fonttools==4.63.0`. To recreate `src/sfnt_constants.xl`, run
`test/generate_sfnt_constants.py` with the FreeType 2.15.0 include
directory and the output path. FreeType 2.14.2 contains the same numeric
values for its subset of the catalog. The additional tag numbers can
also be passed to the raw table reader.

Run `xl run examples/cache.xl` with `XLANG_FONT_FIXTURE` set to the
staged font. The example looks up the glyph for A and prints
`FreeType cache example ok`. Set `XLANG_SFNT_TTC_FIXTURE` as above for
`test/cache.xl`. It also checks request scope, callback errors,
reentry, reset and retained glyphs. Run `test/cache_native.c` against
the staged bridge and FreeType with the staged font path as its sole
argument. It compares cached glyph and bitmap data with direct FreeType
calls and checks reference limits. To inject allocation faults, compile
`freetype_cache.c` with `-Dmalloc=cache_test_malloc
-Dcalloc=cache_test_calloc`, link the bridge sources into the test,
and define `XL_TEST_CACHE_ALLOCATOR` for `test/cache_native.c`.

Set `XLANG_SVG_FONT_FIXTURE` to `test/fixtures/svg_fixture.ttf`.
Run `xl run examples/svg.xl` to read the compressed fixture's SVG
document and `xl run test/svg.xl` to check transforms and lifetimes.
The example prints `FreeType SVG document example ok`.
`test/build_svg_fixture.py` builds the fixture with
`fonttools==4.63.0`.

Generate `test/fixtures/svg_hooks_fixture.ttf` with the same script
and `--svg-only`, which removes the competing COLR data from the
rendering fixture. Set `XLANG_SVG_HOOKS_FIXTURE` to that path. Run
`xl run examples/svg_hooks.xl` for a renderer specific to the sample
rectangle or `xl run test/svg_hooks.xl` for hook order, failures, cache
retry and library lifetime. The sample prints
`FreeType SVG hook example ok`. Run `test/svg_hooks_native.c` against
the staged bridge and FreeType with the same font path as its argument.
To inject allocation failure during hook installation, compile
`freetype_svg_hooks.c` with `-Dcalloc=svg_hook_test_calloc`, link the
bridge sources into the test, and define `XL_TEST_SVG_HOOKS_ALLOCATOR`
for `test/svg_hooks_native.c`.

`Face.fontFormat()` and `Face.x11FontFormat()` return optional strings.
`Face.postscriptName()` returns optional bytes.
`glyphName()` returns owned bytes without the trailing NUL. Use
`glyphNameInto()` with a reusable `Buffer` to keep FreeType's native
NUL-termination and truncation behavior. `postscriptInfo()` and
`postscriptPrivate()` expose the Type 1 records. The raw
`postscriptValueSize()` and `postscriptValueInto()` methods follow
FreeType's size query and copy contract, including `-1` for an absent
value. `postscriptValue()` allocates the result and leaves the native
scalar layout and any trailing NUL intact. The optional text accessors
preserve the difference between absent and empty values. Snapshots own
their text bytes and can outlive the face.

The format-specific methods also expose BDF properties and their active
union member, CID registry, ordering and supplement, WinFNT headers,
embedding flags and GASP flags. `errorString()` returns a missing value
when the native FreeType build omits descriptions for that error.

Set `XLANG_METADATA_FIXTURES` to `test/fixtures` and
`XLANG_MM_FONT_FIXTURE` to `test/fixtures/master_fixture.pfa`. Run
`xl run examples/metadata.xl` or `xl run test/metadata.xl`.
`test/build_metadata_fixtures.py` takes an output directory and rebuilds
the four synthetic metadata fixtures with `fonttools==4.63.0`.
`test/generate_metadata_constants.py` takes the SDK include directory
and `src/metadata_constants.xl` as positional arguments. Its optional
`--assertions` output is a C file that checks the numeric values against
the SDK headers.

Link `test/metadata_native.c` with the candidate bridge and FreeType.
Pass `master_fixture.pfa`, `metadata_bitmap.bdf`, `metadata_cid.otf`,
`metadata_win.fnt` and `metadata_tt.ttf` in that order. To test allocation
failure, compile `freetype_metadata.c` with
`-Dmalloc=metadata_test_malloc`, link that object into the witness, and
compile the witness with `-DXL_TEST_METADATA_ALLOCATOR`.

`Face.advance()` and `Face.advances()` return horizontal or vertical
advances in font units with `FT_LOAD_NO_SCALE`, or in 16.16 pixels after
scaling. `FT_ADVANCE_FLAG_FAST_ONLY` keeps FreeType's driver and hinting
checks. `advances()` owns its result independently of the face. Call
`close()` to release the vector early. For repeated queries, reserve
`count * advanceElementSize()` bytes in a `Buffer` and call `advancesInto()`.
Use `advanceBufferAt()` to read each native `FT_Fixed` value on either
32-bit-long or 64-bit-long platforms. If FreeType writes a prefix before an
error, that prefix remains in the caller's buffer.

`charVariantIndex()` and `charVariantIsDefault()` keep FreeType's missing
and default-result sentinels. `variantSelectors()`, `variantsOfChar()`
and `charsOfVariant()` return snapshots of the native zero-terminated
lists. The snapshots omit the terminator, preserve absent versus empty
lists, and survive later FreeType calls and face closure. Load a glyph
with `FT_LOAD_NO_RECURSE` before reading `subglyphCount()` and
`subglyphInfo()`. Interpret component arguments using the returned flags.

Set `XLANG_METRICS_FIXTURE` to `test/fixtures/metrics_fixture.ttf`. Run
`xl run examples/metrics.xl` to look up and measure a variant glyph.
`xl run test/metrics.xl` also needs `XLANG_FONT_FIXTURE` and
`XLANG_SVG_HOOKS_FIXTURE` as described above. The test checks horizontal
and vertical advances, invalid bounds, composite glyphs, variation lists
and errors from SVG rendering hooks during fallback. Run
`test/build_metrics_fixture.py <output-file>` with `fonttools==4.63.0`
to regenerate the synthetic font.

Link `test/metrics_native.c` with the candidate bridge and FreeType and
pass the metrics fixture as its only argument. For the allocation
failure test, compile all bridge sources into the witness, with
`-Dmalloc=metrics_test_malloc` only for `freetype_metrics.c`. Compile the
witness with `-DXL_TEST_METRICS_ALLOCATOR`.

The fixed-point functions follow FreeType's arithmetic and rounding rules.
`Fixed` and `Angle` use native `c_long`. Supply values in the documented
signed 32-bit range even when `c_long` is wider. Angles use 16.16 degrees
and `atan2(x, y)` takes the horizontal coordinate first. Matrix and vector
operations return value records. `matrixMultiply(left, right)` computes
`left * right` and `matrixInvert()` returns the native status with the
resulting matrix. Run `xl run examples/computations.xl` and
`xl run test/computations.xl` without a font file. Link
`test/computations_native.c` directly with FreeType to compare the numeric
output and verify the angle constants.

Call `Library.setLcdFilter()` or `setLcdFilterWeights()` on builds with
FreeType's ClearType-style subpixel filtering. `LcdFilterWeights.taps`
holds five weights in 1/256 units. Harmony builds use `setLcdGeometry()`
with three 26.6-pixel vectors in red, green and blue order. The methods
return the status from the active backend. Render with
`FT_RENDER_MODE_LCD` or `FT_RENDER_MODE_LCD_V` to apply the setting to
the library's faces. Set `XLANG_FONT_FIXTURE` as above and run
`xl run examples/lcd.xl` and `xl run test/lcd.xl`. Link
`test/lcd_native.c` directly with FreeType and pass the same font fixture.
The native witness compares the rendered bytes and emits the same status,
layout and bitmap checksums as the xlang test.

Type 1 faces can read supplemental metrics with `attachFile(path)`,
`attachMemory(bytes)`, or `attachStream(length, reader, closer)`. A file
path uses UTF-8, including on Windows. Attachment reads are synchronous.
The reader receives a scoped `AttachmentRead` with the absolute `offset()`
and requested `count()`. Call `write(bytes, offset, count)` to append a
slice to the native destination and return zero to report how many bytes
were written. A zero-count request is a seek. Return a nonzero FreeType
status to fail the operation. The optional closer runs when FreeType is
done with the stream, including on read or parse failure. The face stays
open, and operations on it are guarded while its callbacks run.

`trackKerning(pointSize, degree)` returns the FreeType status and a 16.16
adjustment in points. Pass the point size in 16.16 units as well. Pair
kerning from an attached AFM is available through `kerning()`. When the
Type 1 driver begins parsing a replacement, it discards the previous
metrics, so a failed replacement may leave the face without kerning data.

Set `XLANG_ATTACHMENT_FIXTURE` to `test/fixtures/attachment_fixture.afm`
and `XLANG_MM_FONT_FIXTURE` to the Type 1 fixture listed above. Run
`xl run examples/attachment.xl` and `xl run test/attachment.xl`.
For a non-ASCII path test, set `XLANG_ATTACHMENT_UNICODE_FIXTURE` to a
copy of the AFM with a non-ASCII filename. Link `test/attachment_native.c`
with the candidate bridge and FreeType, then pass the Type 1 and AFM paths
in that order. The native witness also injects allocation failures.

`Face.newSize()` creates an alternate size for the same face. Call
`FaceSize.activate()` before setting its pixel or character size. Size
metrics are snapshots and can be read while another size is active.
The face owns all native sizes and releases them when it closes.
`FaceSize.close()` releases one size early. Closing an active size lets
FreeType select another size if one exists. Size handles expire when the
face closes.

Use `initialSizeMetrics()`, `activateInitialSize()` and
`discardInitialSize()` for the original size created when opening the
face. `hasActiveSize()` checks whether the face currently has a size.
If all sizes were closed, create and activate a new one before asking
for active-size metrics or performing scaled operations. The package
handles the missing-size state for strike selection, scaled kerning
and the COLR operations that require a scale.

`Library.trueTypeEngineType()` reports the compiled bytecode interpreter.
The deprecated patent and unpatented-hinting methods return the native
compatibility values. The tested backends return `false` for both.

Run `xl run examples/sizes.xl` with `XLANG_METRICS_FIXTURE` set as above.
`xl run test/sizes.xl` also uses `XLANG_METADATA_FIXTURES`,
`XLANG_COLOR_FONT_FIXTURE`, `XLANG_MM_FONT_FIXTURE` and
`XLANG_ATTACHMENT_FIXTURE`. Link `test/sizes_native.c` with the bridge
and FreeType and pass `metrics_fixture.ttf` and `metadata_win.fnt` in
that order. The witness tests allocation failures during size creation
and checks that deleting a face releases its remaining sizes.

## Synthetic styles and font validation

Run `examples/synthesis.xl` with `XLANG_FONT_FIXTURE` pointing to
`resources/font_fixture.ttf`. Load the original glyph before each variant.
`emboldenGlyph()` and `obliqueGlyph()` use the default strengths.
`adjustGlyphWeight(x, y)` takes 16.16 fractions of an em. `slantGlyph(x, y)`
takes fixed-point slants. Weight adjustment can change advance and metrics.
These mutate the current glyph slot. Oblique and slant apply to outlines.

`Face.validateOpenType(flags)`, `validateTrueTypeGX(flags)` and
`validateClassicKern(flags)` return the original FreeType status plus an
array of independent `ValidatedTable` snapshots. Each carries a numeric
SFNT tag and bytes. The binding frees the validator allocations even if
copying throws. A validator missing from the native build can return
`FT_Err_Unimplemented_Feature`. Check status before interpreting an empty
array. The OpenType API can validate MATH without returning its bytes.

`pfrMetrics()` returns status, outline resolution, metrics resolution and
two scales. Non-PFR fonts supply fallback metrics with a nonzero status.
`pfrKerning(left, right)` and `pfrAdvance(index)` use native glyph indexes.
For a PFR font, advances and kerning use **metrics units**. Convert a short
horizontal run with `freetype.mulFix(total, sx)` to get 26.6 pixel units.
The generic unscaled kerning call instead uses **outline units**. For a
missing character, `charIndex` returns 0. Its PFR advance reports an error,
while a missing kerning pair yields a zero adjustment.

Set `XLANG_PFR_FIXTURE` to the absolute path of `test/fixtures/spacing.pfr`
and run `examples/label_spacing.xl`. At 32 pixels, the AV label takes 41
pixels before kerning and 38 pixels afterwards. The font contains three
original polygonal glyphs (A, V and Greek capital delta). Regenerate it with
`python test/build_pfr_fixture.py`. The font uses 1024 outline and 2048
metrics units per em. The example measures short left-to-right labels.
It does not shape complex scripts or measure the ink bounding box.
`test/pfr.xl` also checks file and memory loading, asymmetric pixel scales,
positive and negative pairs, rasterization, truncated input and access after
close.

On the 267-byte variant with only three pairs, the packaged Linux FreeType
2.14.2 reports 0 for ΔV even though the table encodes +64. The packaged
Windows FreeType 2.15.0 reports +64. Both return -128 for VA and agree
on all pairs of the regular 273-byte font. The binding preserves the SDK
result. In a development checkout, run `python tools/check_freetype_pfr.py
--cli PATH_TO_XL --package-root PATH_TO_EXTLIBS --receipt pairs.json` to
compare native C, JIT and standalone AOT results from file and memory faces.
The receipt lists differences from the encoded values separately.

## Compressed input

`Face.gzipUncompressInto(source, output)` uses the active face allocator
for zlib decompression. Pre-size the output Buffer. Check the returned status
before reading the byte count. For compressed font streams use
`CompressedStream.openGzip`, `openBzip2` or `openLZW`. These retain their own
copy of the source. Read with `readInto(offset, output)` and use its actual
byte count. A zero count can indicate EOF or a codec read failure.
`sizeHint()` may be an upper bound. Close the stream after use.

## Lists and native callbacks

`NativeList` wraps the FreeType intrusive list. A `ListNode` holds borrowed
user data and can belong to one list at a time. Use `add` for the tail and
`insert` for the head. Removing a node detaches it for reuse. Use `find`
to compare data addresses. Retained nodes survive list closure. Keep the
payload alive for as long as any consumer uses its pointer.
`iterate(visitor)` stops on a nonzero return. `clear(dispose)` finalizes nodes
with an optional synchronous payload callback. Callback exceptions propagate
and reentering the same list is rejected. Closing the list releases its
references without destroying borrowed payloads. See `test/list.xl`.

## Library properties and host integration

Use `Library.interpreterVersion()` and `setInterpreterVersion(value)` to
query and select the TrueType interpreter. Faces can set or reset a random
seed and the no-stem-darkening override. See `test/modules.xl`.

`src/native.xl` also provides low-level module and renderer access for
hosts that own all their C handles. `nativeNewLibrary()` uses a default
allocator unless given a live FT_Memory. Install default modules explicitly.
Pair each native reference with a corresponding `nativeDoneFace` or
`nativeDoneLibrary`. Use only raw handles in this API. Keep module classes,
allocator records, callback code and configuration pointers valid until
FreeType has finished using them. A raw C file path follows the platform
encoding. Prefer managed faces for Unicode paths on Windows. Raw properties
require storage of the exact native type. The legacy bitmap initializer
expects a writable FT_Bitmap. Logging and tracing are process-wide and
depend on build options. Debug and logging hooks require native functions
with the upstream calling convention. Never pass xlang closures directly.

Run `tools/check_freetype_api.py --package-root <root> --receipt <json>`
to inventory the SDK exports, C bridge imports, xlang declarations and
inline adapters. Use `tools/check_native_extlib.py freetype` for runtime
regression tests. Symbol references alone do not prove runtime behavior.

## 比较小字号标签的笔画

[标签笔画](examples/label_weight.xl)用两张新打开的字体面渲染 12 像素的字母 A，
分别统计关闭笔画加深和使用自定义曲线时所有像素的灰度总和。
将 `XLANG_FONT_FIXTURE` 指向包内 `resources/font_fixture.ttf`，
设置 `XLANG_FONT_REPORT=1` 后运行 `xl run examples/label_weight.xl` 查看两次结果。
数值取决于字体、字号和渲染配置。自动提示器的笔画加深仍是 FreeType 的实验功能。

`Library` 支持以下按驱动设置的属性。使用 `DRIVER_AUTOFITTER`、`DRIVER_CFF`、
`DRIVER_TYPE1` 和 `DRIVER_CID` 选择自动提示器、CFF、Type 1 和 CID。
每套配置属于一个库实例，同一实例上的改动和字体渲染需串行进行。

- `darkeningCurve(driver)` 返回状态和四个控制点的副本。编辑 `DarkeningCurve.values`
  后调用 `setDarkeningCurve(driver, curve)`。八个整数按笔画宽度、加深量交替排列，
  单位是千分之一像素。宽度按升序排列，加深量按降序排列且在 0 到 500 之间，
  相邻点连线的斜率要大于 -1。
- `noStemDarkening(driver)` 读取禁用标志。传入 `setNoStemDarkening(driver, false)`
  启用笔画加深。自动提示器的设置和原 `autoHintNoStemDarkening` 共用同一属性。
- CFF、Type 1 和 CID 支持 `hintingEngine` 和 `setHintingEngine`。
  `FT_HINTING_ADOBE` 和 `FT_HINTING_FREETYPE` 的实际可用性取决于编译配置。
  这些驱动也可用 `setDriverRandomSeed` 设置字形指令的随机种子，非正值恢复字体给定的值或默认值。
- 所有设置方法都返回 FreeType 状态码。读取失败返回非零状态和清零的输出。
  例如自动提示器没有 `hinting-engine` 属性。关闭库后调用以上方法会抛出异常。

## Signed distance fields for a glyph atlas

[The atlas stroke example](examples/atlas_stroke.xl) renders a glyph at 48 pixels and
counts the pixels in a two-pixel outer stroke. Set `XLANG_FONT_FIXTURE` to the
packaged font. To print the fill and stroke counts, also set `XLANG_FONT_REPORT=1`.

Call `library.setSdfSpread(8)` before rendering an outline with
`face.renderGlyph(freetype.FT_RENDER_MODE_SDF)`. To start with a bitmap,
render in normal mode first, configure the bitmap module with
`library.setSdfSpread(8, true)`, then render in SDF mode. The two renderers
have separate settings. Check each returned FreeType error code.

| Getter | Setter | Meaning |
| --- | --- | --- |
| `sdfSpread` | `setSdfSpread` | Distance from the contour to the edge of the field, in pixels. The pinned builds accept 2 through 32. |
| `sdfFlipSign` | `setSdfFlipSign` | Reverse the sign of the distance values. |
| `sdfFlipY` | `setSdfFlipY` | Reverse the order of rows. |
| `sdfOverlaps` | `setSdfOverlaps` | Set the renderer's overlap option. This does not guarantee correct output for arbitrary self-intersecting outlines. |

The last argument of each method selects the bitmap module when true and
defaults to the outline module. Getters return an error code and a value.
These are library-wide properties. Serialize changes with rendering and
restore settings before returning a shared library to another user.

With the default sign, the contour is near 128. A spread of 8 represents
about 16 sample levels per pixel, so values from 96 through 127 give a
two-pixel band outside the contour. [Rendering checks](test/sdf.xl)
compare the full mirrored field using a sheared glyph. [Bounds tests](test/sdf_bounds.xl)
also check rejected spread settings and independent library instances.

## Small text and auto-hinting

Run [price_label.xl](examples/price_label.xl) with `XLANG_FONT_FIXTURE`
pointing at `resources/font_fixture.ttf`. Set `XLANG_FONT_REPORT=1` to see
the measured height of a lower-case x at 10, 12, 14 and 16 pixels. The
example uses `FT_LOAD_FORCE_AUTOHINT` and converts the metrics from 26.6
units to pixels. The result depends on the font and rasterizer.

- `Library.autoHintNoStemDarkening()` returns the status and current setting
  for the auto-hinter. `setAutoHintNoStemDarkening(true)` disables stem
  darkening for this driver. Face overrides are separate.
- `Face.setXHeightLimit(ppem)` affects only this face. For eligible scripts,
  the auto-hinter favors rounding the x height up from 6 pixels per em
  through the supplied limit. Use zero to disable it. Read it back with
  `xHeightLimit()`.
- `autoHintEntry(glyph)` returns the status and a copy of one entry in
  FreeType's experimental glyph-to-script map. Treat the full value as
  opaque. It can include internal flags. `copyAutoHintEntry(source, target)`
  copies it within the same face. Apply changes before loading the first
  auto-hinted glyph. Use glyph indices from `charIndex`, not code points.
  No map pointer escapes into xlang.

Check the FreeType status before using any result. An invalid glyph index
leaves the map unchanged. The initial request can fail when allocating
the face's auto-hint data. After increasing the memory budget, retry on
the same face.

## Diagnosing font errors

[backup_font.xl](examples/backup_font.xl) retries a damaged embedded label
font with a file from `XLANG_FONT_FIXTURE` and renders the letter A.
Set `XLANG_FONT_REPORT=1` to print the first failure. Only an unknown or
invalid file format selects the backup. Other failures, including low
memory, propagate to the caller.

- Compare `status == 0` for success. For specific errors, use
  `errorEquals(status, FT_Err_Out_Of_Memory)` or negate the result.
  Like `FT_ERR_EQ` and `FT_ERR_NEQ`, these comparisons ignore the module
  bits. `errorBase(status)` returns the low byte. `errorModule(status)`
  returns the unshifted mask, which may be zero.
- `errorName(status)` returns a symbolic identifier such as
  `FT_Err_Invalid_Argument`. `errorDescription(status)` returns the SDK
  description. Both use the installed header's list of 95 errors, including
  zero for success. Unknown base codes and values outside 0 through 65535
  return null. Keep the original status for logging.
- `errorString(status)` still calls the native library and can return null
  when that build omits error strings. The header lookups work without
  creating a library, including after a failed allocator setup.

## Font engine memory budget

`Library.open(MemoryBudget(limit))` installs a managed `FT_Memory` on a new
library. Keep the budget in a variable to read `usage()` or share the limit
across libraries. A zero limit permits unlimited growth. The no-argument
`Library.open()` continues to use the default allocator. See
[font_budget.xl](examples/font_budget.xl) for rendering a shipping label with
a 4 MiB limit. Set `XLANG_FONT_FIXTURE` to the package's
`resources/font_fixture.ttf` or a local TrueType file.

The limit covers the payload bytes requested through this allocator. Budget
headers, allocator overhead, temporary realloc copies, file and stream
buffers, the binding's copy of a memory font, exported pixels and xlang
objects are outside it. Do not use this counter to limit total process memory.
Serialize calls across **all** libraries and dependent objects sharing the same
budget, including shutdown and reading the counters.

- `usage()` snapshots the byte `limit`, current `used` bytes, `peak` bytes,
  live `blocks` and live `libraries`. The cumulative counters distinguish
  successful `allocations`, `reallocations`, `frees` and failed requests
  (`failures`). A failed resize leaves the original allocation intact.
- `setLimit(bytes)` allows lowering the ceiling below live usage. Existing
  blocks survive and can shrink or be freed. `failNextAllocation()` refuses
  one subsequent allocation or growing resize across the shared budget.
  FreeType may recover from an internal refusal. Check both the operation's
  status and the failure counter. A refusal during default module setup
  aborts library creation with `FT_Err_Out_Of_Memory`.
- `close()` releases only the caller's budget reference. Each library retains
  the allocator until its last dependent handle has closed. During teardown,
  the module host is released with `FT_Done_Library`. Close twice safely.
  For foreign memory callbacks the raw `nativeNewLibrary(memory)` path still
  requires the caller to keep the allocator alive through final teardown.
