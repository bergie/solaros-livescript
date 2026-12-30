/* Host test for the script's plumb helpers (adapter/plumb.h), no device
 * required: the script's message translated into the typed request of the
 * native plumb ABI. cc -I<solar_os>/include plumb_test.c -o plumb_test */
#include "../adapter/plumb.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static plumbRequest request;
static char buffer[PLUMB_MESSAGE_MAX + 1];

static bool parse(const char *path, const char *message)
{
    memset(&request, 0, sizeof(request));
    memset(buffer, 0, sizeof(buffer));
    return plumbParseRequest(path, message, buffer, sizeof(buffer), &request);
}

static void parsedIs(const char *path, const char *message, const char *to,
    const char *url, const char *pathField, const char *wdir,
    const char *position, bool focus, const char *body)
{
    assert(parse(path, message));
    assert(request.to == NULL || !strcmp(request.to, to ? to : ""));
    assert((request.to != NULL) == (to != NULL));
    assert((request.url != NULL) == (url != NULL));
    assert(request.url == NULL || !strcmp(request.url, url));
    assert((request.path != NULL) == (pathField != NULL));
    assert(request.path == NULL || !strcmp(request.path, pathField));
    assert((request.wdir != NULL) == (wdir != NULL));
    assert(request.wdir == NULL || !strcmp(request.wdir, wdir));
    assert(!strcmp(request.position, position));
    assert(request.focus == focus);
    assert((request.body != NULL) == (body != NULL));
    assert(request.body == NULL ||
        (request.bodyLength == strlen(body) && !strcmp(request.body, body)));
    printf("  parsed \"%.*s\" -> to=%s url=%s path=%s wdir=%s pos=%s focus=%d body=%.*s\n",
        (int)strnlen(message, 32), message, to ? to : "-", url ? url : "-",
        pathField ? pathField : "-", wdir ? wdir : "-", position,
        focus, body ? (int)strnlen(body, 16) : 0, body ? body : "");
}

static void rejectedIs(const char *path, const char *message)
{
    assert(!parse(path, message));
    printf("  rejected \"%.*s\"\n", (int)strnlen(message ? message : "", 32),
        message ? message : "");
}

int main(void)
{
    printf("plumb_test:\n");

    /* the typed fields, and the script's directory as wdir for a relative
     * path to land next to the script, as loadFile() finds files */
    parsedIs("/sdcard/scripts/demo.sc", "to: edit\npath: plumb.sc\n",
        "edit", NULL, "plumb.sc", "/sdcard/scripts", "", false, NULL);
    parsedIs("/sdcard/scripts/demo.sc", "path: notes/todo.md\nline: 32\n",
        NULL, NULL, "notes/todo.md", "/sdcard/scripts", "+32:1", false, NULL);
    parsedIs("demo.sc", "path: notes/todo.md\n",
        NULL, NULL, "notes/todo.md", NULL, "", false, NULL);
    parsedIs("/demo.sc", "path: x\n",
        NULL, NULL, "x", "/", "", false, NULL);
    parsedIs(NULL, "path: /books/x.epub\n",
        NULL, NULL, "/books/x.epub", NULL, "", false, NULL);

    /* the script's own wdir stands */
    parsedIs("/sdcard/scripts/demo.sc", "wdir: /elsewhere\npath: x\n",
        NULL, NULL, "x", "/elsewhere", "", false, NULL);
    parsedIs("/sdcard/scripts/demo.sc", "wdir:\npath: x\n",
        NULL, NULL, "x", "", "", false, NULL); // the script's word: the dispatcher judges it

    /* focus: the display goes to the target only when the script asks */
    parsedIs("/x/demo.sc", "to: edit\npath: x\nfocus: yes\n",
        "edit", NULL, "x", "/x", "", true, NULL);
    parsedIs("/x/demo.sc", "to: edit\npath: x\nfocus: no\n",
        "edit", NULL, "x", "/x", "", false, NULL);
    rejectedIs("/x/demo.sc", "to: edit\npath: x\nfocus: maybe\n");
    rejectedIs("/x/demo.sc", "to: edit\nfocus: yes\nfocus: no\n");

    /* the position: a cursor alone, or a line with its column, in any
     * order; ambiguous combinations are rejected */
    parsedIs("/x/demo.sc", "path: x\ncursor: 128\n",
        NULL, NULL, "x", "/x", "+128", false, NULL);
    parsedIs("/x/demo.sc", "path: x\nline: 12\ncol: 3\n",
        NULL, NULL, "x", "/x", "+12:3", false, NULL);
    parsedIs("/x/demo.sc", "path: x\ncol: 3\nline: 12\n",
        NULL, NULL, "x", "/x", "+12:3", false, NULL);
    rejectedIs("/x/demo.sc", "path: x\ncursor: 1\nline: 2\n");
    rejectedIs("/x/demo.sc", "path: x\ncursor: 1\ncol: 2\n");
    rejectedIs("/x/demo.sc", "path: x\ncol: 3\n");
    rejectedIs("/x/demo.sc", "path: x\ncursor: abc\n");
    rejectedIs("/x/demo.sc", "path: x\ncursor: 1234567890\n");
    rejectedIs("/x/demo.sc", "path: x\ncursor:\n");

    /* the body: the text after the first empty line, verbatim */
    parsedIs("/x/demo.sc", "url: mailto:someone@example.net\n\nSee the log.\nMore.\n",
        NULL, "mailto:someone@example.net", NULL, "/x", "", false,
        "See the log.\nMore.\n");
    parsedIs("/x/demo.sc", "to: notes\npath: todo.md\n\nshopping\n\ncash\n",
        "notes", NULL, "todo.md", "/x", "", false, "shopping\n\ncash\n");
    parsedIs("/x/demo.sc", "to: notes\n\n", "notes", NULL, NULL, "/x", "", false, NULL);
    parsedIs("/x/demo.sc", "to: notes", "notes", NULL, NULL, "/x", "", false, NULL);
    parsedIs("/x/demo.sc", "to: notes\n\nbody\n\nmore\n",
        "notes", NULL, NULL, "/x", "", false, "body\n\nmore\n");

    /* the values pass as the script's word, space and tab trimmed, CRLF
     * tolerated; the body keeps its carriage returns */
    parsedIs("/x/demo.sc", "to:  edit  \r\npath:\tx \r\n\r\nbody\r\nline\r\n",
        "edit", NULL, "x", "/x", "", false, "body\r\nline\r\n");

    /* a header key the native request cannot carry rejects the message,
     * as does a repeated one or a line without a colon */
    rejectedIs("/x/demo.sc", "to: edit\npath: x\npage: 3\n");
    rejectedIs("/x/demo.sc", "to: edit\nsrc: demo\n");
    rejectedIs("/x/demo.sc", "to: edit\nto: web\n");
    rejectedIs("/x/demo.sc", "to : edit\n");
    rejectedIs("/x/demo.sc", "path notes.md\n");
    rejectedIs("/x/demo.sc", ": edit\n");

    /* no destination, no post */
    rejectedIs("/x/demo.sc", "\nbody only");
    rejectedIs("/x/demo.sc", "");
    rejectedIs("/x/demo.sc", NULL);

    /* caps: over the message cap, or over the caller's buffer, no post */
    {
        char edge[PLUMB_MESSAGE_MAX + 2];
        memcpy(edge, "path:", 5);
        memset(edge + 5, 'x', PLUMB_MESSAGE_MAX - 5);
        edge[PLUMB_MESSAGE_MAX] = 0;
        assert(strlen(edge) == PLUMB_MESSAGE_MAX);
        assert(parse("/x/demo.sc", edge)); /* fits the cap exactly */
        assert(!strcmp(request.path, edge + 5));
        printf("  cap-filling message accepted (%zu bytes)\n", strlen(edge));

        edge[PLUMB_MESSAGE_MAX] = '\n';
        edge[PLUMB_MESSAGE_MAX + 1] = 0;
        rejectedIs("/x/demo.sc", edge); /* one byte over the cap */

        char small[16];
        assert(!plumbParseRequest("/x/demo.sc", "path: notes/todo.md\n",
            small, sizeof(small), &request));
        printf("  small caller buffer rejected\n");
    }

    printf("plumb_test: ok\n");
    return 0;
}
