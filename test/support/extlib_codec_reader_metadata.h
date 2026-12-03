/* 两种方向共用故障注入；Seek、Size、Tell 各自可选。 */
#include <stdio.h>
#include <string.h>

#define META_CHECK(condition) do { \
	if ( !(condition) ) { \
		fprintf(stderr, "%s reader metadata case %zu (%s): %s\n", \
			META_NAME, i, decode ? "decode" : "encode", #condition); \
		return 1; \
	} \
} while (0)

typedef struct {
	const uint8* Data;
	size_t Size, Position;
	xerrkind SizeError, TellError;
	const char* Message;
	const xerror* Cause;
	unsigned Queries;
} meta_reader;

static bool metaRead(ptr user, ptr out, size_t count, size_t* read)
{
	meta_reader* state = user;
	size_t left = state->Size - state->Position;
	*read = count < left ? count : left;
	memcpy(out, state->Data + state->Position, *read);
	state->Position += *read;
	return true;
}

static bool metaQuery(meta_reader* state, xerrkind kind, int32 code)
{
	++state->Queries;
	if ( !kind ) { return true; }
	xrtSetErrorInfo(kind, "test.codec.metadata", code, state->Message);
	state->Cause = xrtGetError();
	return false;
}

static bool metaSize(ptr user, uint64* size)
{
	meta_reader* state = user;
	*size = state->Size;
	return metaQuery(state, state->SizeError, 2061);
}

static bool metaTell(ptr user, uint64* position)
{
	meta_reader* state = user;
	*position = state->Position;
	return metaQuery(state, state->TellError, 2062);
}

typedef struct { unsigned Calls, Final; uint64 Total; bool Known; } meta_progress;

static bool metaReport(const xrtprogress* progress, ptr user)
{
	meta_progress* state = user;
	++state->Calls;
	state->Final += !!(progress->iFlags & XRT_PROGRESS_FINAL);
	state->Total = progress->iTotalInputBytes;
	state->Known = !!(progress->iFlags & XRT_PROGRESS_TOTAL_KNOWN);
	return true;
}

static int testReaderMetadataMode(const uint8* frame, size_t frameSize, xseekproc seek)
{
	static const struct {
		xerrkind SizeError, TellError;
		bool Progress, Size, Tell, Known, Invalid;
		unsigned Queries;
		int Failure;
	} cases[] = {
		{XERR_IO, 0, true, true, true, false, false, 1, 2061},
		{0, XERR_MEMORY, true, true, true, false, false, 2, 2062},
		{XERR_UNSUPPORTED, 0, true, true, true, false, false, 1, 0},
		{0, XERR_UNSUPPORTED, true, true, true, false, false, 2, 0},
		{XERR_IO, XERR_MEMORY, false, true, true, false, false, 0, 0},
		{0, XERR_MEMORY, true, false, true, false, false, 0, 0},
		{0, 0, true, true, false, false, false, 1, 0},
		{0, 0, true, true, true, true, false, 2, 0},
		{XERR_IO, 0, true, true, true, false, true, 0, 0},
	};
	char message[320];
	memset(message, 'e', sizeof(message) - 1);
	message[sizeof(message) - 1] = 0;

	for ( unsigned decode = 0; decode < 2; ++decode ) {
		size_t count = decode ? frameSize : 3;
		uint8 input[64] = {0xff};
		if ( count >= sizeof(input) ) { return 1; }
		memcpy(input + 1, decode ? frame : (const uint8*)"abc", count);
		for ( size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i ) {
			const xreaderops ops = {metaRead, seek, cases[i].Tell ? metaTell : NULL,
				cases[i].Size ? metaSize : NULL, NULL};
			meta_reader state = {input, count + 1, 1, cases[i].SizeError, cases[i].TellError, message, NULL, 0};
			xreader* reader = xrtReaderCreate(&ops, &state);
			xbuffer* output = xrtBufferCreate();
			xwriter* writer = output ? xrtWriterFromBuffer(output) : NULL;
			meta_progress progress = {0};
			struct { META_ERROR Value; uint32 Guard; } error = {{0}, 0x815d003bu};
			META_OPTIONS options;
			META_API(OptionsInit)(&options);
			if ( cases[i].Invalid ) { options.iVersion = 0; }
			META_CHECK(reader && writer);
			xrtClearError();
			xrtprogressproc notify = cases[i].Progress ? metaReport : NULL;
			bool ok = decode ? META_API(DecompressStream)(reader, writer, &options, notify, &progress, &error.Value)
				: META_API(CompressStream)(reader, writer, &options, notify, &progress, &error.Value);
			if ( cases[i].Failure || cases[i].Invalid ) {
				META_CHECK(!ok && state.Position == 1 && !output->Size && !progress.Calls);
				if ( cases[i].Invalid ) {
					META_CHECK(error.Value.iCode == META_CODE(ARGUMENT));
				} else {
					const xerror* cause = xrtGetError();
					bool memory = cases[i].Failure == 2062;
					META_CHECK(cause && cause == state.Cause && xrtErrorKind(cause) == (memory ? XERR_MEMORY : XERR_IO));
					META_CHECK(xrtErrorCode(cause) == cases[i].Failure && strcmp(xrtErrorMessage(cause), message) == 0);
					META_CHECK(error.Value.iCode == (memory ? META_CODE(MEMORY) : META_CODE(IO)));
					META_CHECK(error.Value.iBackendCode == cases[i].Failure && !error.Value.iInputOffset && !error.Value.iOutputOffset);
					META_CHECK(error.Value.sMessage[sizeof(error.Value.sMessage) - 1] == 0 &&
						!memcmp(error.Value.sMessage, message, sizeof(error.Value.sMessage) - 1));
				}
			} else {
				xbuffer* unpacked = NULL;
				META_CHECK(ok && !xrtGetError() && state.Position == state.Size);
				META_CHECK((progress.Calls > 0) == cases[i].Progress && progress.Final == cases[i].Progress);
				META_CHECK(progress.Known == cases[i].Known && progress.Total == (cases[i].Known ? count : 0));
				if ( !decode ) { META_CHECK(META_API(Decompress)(output->Data, output->Size, NULL, &unpacked, NULL)); }
				xbytesview plain = xrtBufferView(decode ? output : unpacked);
				META_CHECK(plain.Size == 3 && !memcmp(plain.Data, "abc", 3));
				xrtBufferDestroy(unpacked);
			}
			META_CHECK(state.Queries == cases[i].Queries && error.Guard == 0x815d003bu);
			xrtClearError();
			META_CHECK(xrtReaderDestroy(reader) && xrtWriterDestroy(writer));
			xrtBufferDestroy(output);
		}
	}
	puts(META_NAME " reader metadata: 18 cases, PASS");
	return 0;
}

static int testReaderMetadata(const uint8* frame, size_t frameSize)
{
	return testReaderMetadataMode(frame, frameSize, NULL);
}

#undef META_CHECK
#undef META_NAME
#undef META_API
#undef META_CODE
#undef META_ERROR
#undef META_OPTIONS
