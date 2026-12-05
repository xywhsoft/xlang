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

Use `Document.catalog()`, `page()`, `objectAt()` or `findObject()` to inspect
the graph of a document opened for reading. `objectAt()` and `page()` accept
zero-based indices. `findObject()` accepts a PDF object number. Dictionaries
and arrays expose type codes, names, text, counted binary values, numbers,
booleans, dates in Unix seconds and nested values. The type code distinguishes
a missing value from an explicit PDF null. Binary values and text returned to
xlang own their storage. Objects, dictionaries and arrays borrow native state
from their document and reject operations after its explicit close.

`PdfObject.openStream()` opens an individual object stream, and
`openPageStream()` selects a page content stream by index. Both accept a
`decode` flag. `ReadStream` exposes `read()`, `peek()`, `consume()` and `close()`.
PDFio permits one active stream per document. Close it before inspecting other
objects in the same document. Closing the document also closes its active
stream. Coordinate concurrent operations on a document in the caller.

`examples/inspect.xl` reads a page's media box and its decoded stream.
`test/object_graph.xl` creates a PDF with a cross-reference table and exercises
the graph, binary values and stream ownership.
