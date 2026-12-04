# FreeType

`freetype.open(path, index=0)` opens a file-backed face. Use `setPixelSize`,
`glyphIndex` and `render` to rasterize grayscale glyphs. The returned pixels
are packed top to bottom and remain valid after further renders or after
closing the face. Advance is in 26.6 pixel units. Use a face on one thread at a time.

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

Set `XLANG_FONT_FIXTURE` to the path of a TrueType font containing the Latin
letter A. Run `xl run examples/glyph.xl` to rasterize a glyph, or
`xl run test/integration.xl` to exercise sizing, errors and face lifetime.
Run `xl run examples/face.xl` to inspect and load a glyph from a memory face.
`test/face.xl` uses the staged OpenType fixture and a small bitmap font to
exercise charmap iteration, sizing, missing entries and snapshot lifetime.
Run `xl run examples/glyph_image.xl` for an image rendered after the face
is closed. `test/glyph_images.xl` checks the render modes, glyph copies,
transforms, in-place conversion and image and bitmap lifetimes.
`test/memory_ownership.c` compiles alongside the native binding with
`calloc`, `malloc` and `free` redirected to `test_calloc`, `test_malloc`
and `test_free` in the binding translation unit. Pass the staged font
fixture as its only argument to exercise allocation failure and cleanup.
