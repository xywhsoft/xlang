# pdf

PDF document I/O backed by PDFio. Open a PDF to read its title, version,
page count and page media dimensions. Create a new PDF and append
single-line text pages using the built-in Helvetica font. Use `close()` to
finalize a writable document and surface writer errors. Dimensions are in
points. The text page helper uses PDF's base font encoding.

`examples/document.xl` creates and reopens a PDF. Set `XLANG_PDF_FIXTURE` to
choose its output path. `test/integration.xl` verifies document metadata,
page sizes and error handling. Page rasterization and glyph-level text
extraction are outside this document I/O API.
