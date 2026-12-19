# FreeType

`freetype.open(path, index=0)` opens a file-backed face. Use `setPixelSize`,
`glyphIndex` and `render` to rasterize grayscale glyphs. The returned pixels
are packed top to bottom and remain valid after further renders or after
closing the face. Advance is in 26.6 pixel units. Use a face on one thread at a time.

Set `XLANG_FONT_FIXTURE` to the path of a TrueType font containing the Latin
letter A. Run `xl run examples/glyph.xl` to rasterize a glyph, or
`xl run test/integration.xl` to exercise sizing, errors and face lifetime.
