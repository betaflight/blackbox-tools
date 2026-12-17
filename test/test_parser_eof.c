// Regression test for the end-of-log handling in flightLogParse().
//
// The parser must only report "Data file contained no events" when the file
// ends inside its header (nothing decodable). A log that ends normally (End-of-log
// event), a log truncated after its header, and a header-only file must all stay
// quiet: the message used to be printed at the end of every decoded log.
//
// Usage: built by the test Makefile, run by 'make -C test check'.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

#ifndef O_BINARY
#define O_BINARY 0
#endif

#include "../src/parser.h"

typedef struct {
    int eventCount;
    uint32_t disarmReason;
    int iRows;
} TestState;

static TestState g_state;

static void onFrame(flightLog_t *log, bool frameValid, int64_t *frame, uint8_t frameType, int fieldCount, int frameOffset, int frameSize)
{
    (void) log; (void) frameValid; (void) frame; (void) frameType; (void) fieldCount; (void) frameOffset; (void) frameSize;
    g_state.iRows++;
}

static void onEventCb(flightLog_t *log, flightLogEvent_t *event)
{
    (void) log;
    g_state.eventCount++;
    if (event->event == FLIGHT_LOG_EVENT_DISARM) g_state.disarmReason = event->data.disarm.reason;
}

// Write n as an unsigned variable-byte, the encoding used by the fixtures.
static void writeVB(uint8_t *buf, size_t *len, uint32_t n)
{
    while (n > 127) {
        buf[(*len)++] = (uint8_t) ((n & 0x7f) | 0x80);
        n >>= 7;
    }
    buf[(*len)++] = (uint8_t) (n & 0x7f);
}

static const char HDR[] =
    "H Product:Blackbox flight data recorder by Nicholas Sherlock\n"
    "H Data version:2\n"
    "H Field I name:loopIteration,time\n"
    "H Field I signed:0,0\n"
    "H Field I predictor:0,0\n"
    "H Field I encoding:1,1\n";

static const uint8_t END_OF_LOG[] = {'E', 255, 'E', 'n', 'd', ' ', 'o', 'f', ' ', 'l', 'o', 'g', 0};

// I frame: iteration, time (both unsigned VB).
static void appendIFrame(uint8_t *buf, size_t *len, uint32_t iteration, uint32_t time)
{
    uint8_t tmp[8];
    size_t tl;
    buf[(*len)++] = 'I';
    tl = 0; writeVB(tmp, &tl, iteration); memcpy(buf + *len, tmp, tl); *len += tl;
    tl = 0; writeVB(tmp, &tl, time);      memcpy(buf + *len, tmp, tl); *len += tl;
}

// Event frame: 'E', event id, then one unsigned VB per payload value.
static void appendEventFrame(uint8_t *buf, size_t *len, uint8_t eventId, const uint32_t *vals, int nvals)
{
    uint8_t tmp[8];
    size_t tl;
    buf[(*len)++] = 'E';
    buf[(*len)++] = eventId;
    for (int i = 0; i < nvals; i++) {
        tl = 0; writeVB(tmp, &tl, vals[i]);
        memcpy(buf + *len, tmp, tl); *len += tl;
    }
}

// Parse the given log bytes and return flightLogParse()'s result. The decoder's
// stderr is captured into stderrOut (NUL-terminated, may be empty). The log
// fixture and the stderr capture go to separate files: the fixture contains
// binary field values with NUL bytes, which would truncate any string search.
static bool runParse(const uint8_t *data, size_t len, char *stderrOut, size_t stderrOutSize)
{
    // Created in the current directory: a native Windows build cannot resolve
    // a POSIX /tmp path, so mkstemp() fails there. `make -C test check` runs
    // in test/, where these files are cleaned up before returning.
    char logTmpl[] = "test_parser_eof_log_XXXXXX";
    char errTmpl[] = "test_parser_eof_err_XXXXXX";
    int logFd = mkstemp(logTmpl);
    assert(logFd >= 0);
    assert(write(logFd, data, len) == (ssize_t) len);
    // Close after writing: Windows cannot unlink a file that is still open, so
    // the fixture is reopened below and unlinked after close(fd).
    close(logFd);
    int errFd = mkstemp(errTmpl);
    assert(errFd >= 0);

    // Redirect fd 2 to the capture file so the test can see what the parser prints.
    // errFd stays open as the read handle: dup2 shares its file offset, so after
    // the parse we can rewind it and read back everything the parser wrote.
    fflush(NULL);
    int saved = dup(2);
    assert(saved >= 0);
    // MinGW binds dup2 to _dup2, which returns 0 on success, not the destination descriptor, so a
    // `== 2` check would abort the test on Windows before the parse even runs.
    assert(dup2(errFd, 2) >= 0);

    // O_BINARY keeps the fixture bytes verbatim on Windows (no \n -> \r\n translation).
    int fd = open(logTmpl, O_RDONLY | O_BINARY);
    assert(fd >= 0);

    flightLog_t *log = flightLogCreate(fd);
    bool result = false;
    if (log) {
        result = flightLogParse(log, 0, NULL, onFrame, onEventCb, false);
        flightLogDestroy(log);
    }
    close(fd);
    unlink(logTmpl);

    fflush(NULL);
    assert(dup2(saved, 2) >= 0);
    close(saved);

    lseek(errFd, 0, SEEK_SET);
    ssize_t n = read(errFd, stderrOut, stderrOutSize - 1);
    if (n < 0) n = 0;
    stderrOut[n] = '\0';
    close(errFd);
    unlink(errTmpl);

    return result;
}

static void buildLog(uint8_t *buf, size_t *len, const uint8_t *tail, size_t tailLen)
{
    *len = 0;
    memcpy(buf + *len, HDR, sizeof(HDR) - 1);
    *len += sizeof(HDR) - 1;
    if (tailLen) {
        memcpy(buf + *len, tail, tailLen);
        *len += tailLen;
    }
}

int main(void)
{
    static uint8_t buf[512];
    char stderrOut[4096];
    size_t len;

    // 1. A log that decodes cleanly, with a Disarm event and the End-of-log event.
    {
        buildLog(buf, &len, NULL, 0);
        appendIFrame(buf, &len, 0, 1000);
        uint32_t reason[] = {2};
        appendEventFrame(buf, &len, FLIGHT_LOG_EVENT_DISARM, reason, 1);
        appendIFrame(buf, &len, 1, 2000);
        memcpy(buf + len, END_OF_LOG, sizeof(END_OF_LOG));
        len += sizeof(END_OF_LOG);

        g_state = (TestState) {0};
        bool ok = runParse(buf, len, stderrOut, sizeof(stderrOut));
        assert(ok);
        assert(g_state.eventCount == 2);          // Disarm + Log clean end
        assert(g_state.disarmReason == 2);
        assert(strstr(stderrOut, "contained no events") == NULL);
    }

    // 2. A log truncated after its header: no End-of-log event, stream exhausted.
    {
        buildLog(buf, &len, NULL, 0);
        appendIFrame(buf, &len, 0, 1000);
        appendIFrame(buf, &len, 1, 2000);

        g_state = (TestState) {0};
        bool ok = runParse(buf, len, stderrOut, sizeof(stderrOut));
        assert(ok);
        assert(strstr(stderrOut, "contained no events") == NULL);
    }

    // 3. A file that stops inside its last header line: nothing decodable.
    {
        len = 0;
        memcpy(buf + len, HDR, sizeof(HDR) - 1);
        len += sizeof(HDR) - 1;
        // Truncate mid-line: no newline, so the header never completes.
        const char partial[] = "H Field I name:loopIter";
        memcpy(buf + len, partial, sizeof(partial) - 1);
        len += sizeof(partial) - 1;

        g_state = (TestState) {0};
        bool ok = runParse(buf, len, stderrOut, sizeof(stderrOut));
        assert(!ok);
        assert(strstr(stderrOut, "contained no events") != NULL);
    }

    // 4. A complete header with no frames at all.
    {
        buildLog(buf, &len, NULL, 0);

        g_state = (TestState) {0};
        bool ok = runParse(buf, len, stderrOut, sizeof(stderrOut));
        assert(ok);
        assert(strstr(stderrOut, "contained no events") == NULL);
    }

    // 5. A 0xff data byte between frames is a valid byte, not EOF. On targets
    //    with a signed plain char it used to read back as -1 and stop parsing.
    {
        buildLog(buf, &len, NULL, 0);
        appendIFrame(buf, &len, 0, 1000);
        buf[len++] = 0xff;   // garbage between frames
        appendIFrame(buf, &len, 1, 2000);
        memcpy(buf + len, END_OF_LOG, sizeof(END_OF_LOG));
        len += sizeof(END_OF_LOG);

        g_state = (TestState) {0};
        bool ok = runParse(buf, len, stderrOut, sizeof(stderrOut));
        assert(ok);
        // The garbage byte must be skipped without hanging or truncating the
        // rest of the log: the End-of-log event still arrives.
        assert(g_state.eventCount == 1);
        assert(strstr(stderrOut, "contained no events") == NULL);
    }

    // 6. A damaged header line (no colon) followed by a 0xff byte:
    //    parseHeaderLine() must still detect the end of the header block, and
    //    the parser must terminate instead of peeking the same byte forever.
    {
        const char product[] = "H Product:Blackbox flight data recorder by Nicholas Sherlock\n";
        const char broken[] = "H broken\n";

        // 6a. Only the product line, then the damaged line, then 0xff and EOF:
        //     the parse loop is reached and terminates (no field definitions,
        //     so it cannot decode).
        len = 0;
        memcpy(buf + len, product, sizeof(product) - 1);
        len += sizeof(product) - 1;
        memcpy(buf + len, broken, sizeof(broken) - 1);
        len += sizeof(broken) - 1;
        buf[len++] = 0xff;

        g_state = (TestState) {0};
        assert(!runParse(buf, len, stderrOut, sizeof(stderrOut)));

        // 6b. Full header, then the damaged line, then frames: the damaged
        //     line ends the header block and the log still decodes.
        buildLog(buf, &len, NULL, 0);
        memcpy(buf + len, broken, sizeof(broken) - 1);
        len += sizeof(broken) - 1;
        appendIFrame(buf, &len, 0, 1000);
        memcpy(buf + len, END_OF_LOG, sizeof(END_OF_LOG));
        len += sizeof(END_OF_LOG);

        g_state = (TestState) {0};
        bool ok = runParse(buf, len, stderrOut, sizeof(stderrOut));
        assert(ok);
        assert(g_state.iRows == 1);
        assert(g_state.eventCount == 1);   // the End-of-log event
    }

    printf("PASS test_parser_eof\n");
    return 0;
}