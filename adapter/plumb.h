// The script's plumb helpers (main.cpp, tests/plumb_test.c): translating a
// message in the plumb grammar (Volvelle's sys/plumb shape, SPEC.md §2.3;
// SolarOS's doc/design/plumb.md) into the typed request of SolarOS's native
// plumb ABI. The dispatcher resolves the destination through its configured
// routes and targets: the `to:` address, then a `url:` scheme, then the
// `path:` extension, and hands the request to the target's open file or
// command line. A target with an open-file directory receives the message
// staged, without taking the display; a target that launches by command
// line (the default routes' edit, less, web) needs `focus: yes` in the
// message, and the request then comes up with the content as its arguments.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "solar_os_native_storage_abi.h"

// the message cap of the plumb grammar
#define PLUMB_MESSAGE_MAX 2048

// The typed request of the native plumb ABI: the script's headers become
// these fields, the text after the first empty line becomes the body. The
// pointers name parts of the message buffer (and `dir`), which must stay
// alive while the request is dispatched.
typedef struct
{
    const char *to;    // the `to:` address, or NULL
    const char *url;   // the `url:` address, or NULL
    const char *path;  // the `path:` address, or NULL
    const char *wdir;  // the `wdir:` address, else the script's directory
    char position[32]; // "+CURSOR" or "+LINE:COL", from cursor:/line:/col:
    char dir[SOLAR_OS_NATIVE_STORAGE_PATH_MAX]; // the script's directory
    const char *body;  // the text after the first empty line, or NULL
    size_t bodyLength;
    bool focus; // `focus: yes`
} plumbRequest;

// One header line, split in place at its first colon: the key, and the
// value with its surrounding space and tab trimmed and any carriage return
// gone. The key passes as written: the dispatcher judges its grammar. A
// line without a colon, or an empty key, is not a header.
static bool plumbSplitHeader(char *line, char **key, char **value)
{
    const char *colon = strchr(line, ':');
    if (colon == NULL || colon == line)
        return false;
    *(char *)colon = 0;
    char *rest = (char *)colon + 1;
    while (*rest == ' ' || *rest == '\t')
        rest++;
    char *end = rest + strlen(rest);
    while (end > rest && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r'))
        end--;
    *end = 0;
    *key = line;
    *value = rest;
    return true;
}

// one to nine ASCII digits: what the position grammar carries
static bool plumbDigits(const char *value)
{
    size_t length = strlen(value);
    if (length == 0 || length > 9)
        return false;
    for (const char *p = value; *p != 0; p++)
        if (*p < '0' || *p > '9')
            return false;
    return true;
}

// Translate the message in place: the headers before the first empty line
// become the request's fields, the rest becomes the body. The script's
// directory fills `wdir` when the message names no `wdir:` itself, so that
// a relative `path:` lands next to the script, as loadFile() finds files;
// an absolute path passes as it is. Returns false — and posts nothing —
// when the message is empty, over the message cap, does not fit the
// buffer, names no destination, or carries a header the native request
// cannot carry, a repeated one, or a broken position: the dispatcher
// rejects, never sanitizes, and so does the translation. Values pass as
// the script's word: the dispatcher judges their grammar and ranges.
static bool plumbParseRequest(const char *path, const char *message, char *buffer,
    size_t cap, plumbRequest *request)
{
    if (message == NULL || buffer == NULL || request == NULL || cap == 0)
        return false;
    memset(request, 0, sizeof(*request));
    const size_t length = strlen(message);
    if (length == 0 || length > PLUMB_MESSAGE_MAX || length + 1 > cap)
        return false;
    memcpy(buffer, message, length + 1);

    const char *line = NULL, *column = NULL, *cursor = NULL;
    bool haveWdir = false, haveFocus = false;
    char *scan = buffer;
    for (;;)
    {
        char *newline = strchr(scan, '\n');
        const bool last = newline == NULL;
        if (newline != NULL)
            *newline = 0;
        if (*scan == 0 || strcmp(scan, "\r") == 0)
        {
            // the first empty line ends the header section
            if (!last)
            {
                request->body = newline + 1;
                request->bodyLength = strlen(request->body);
                if (request->bodyLength == 0)
                    request->body = NULL;
            }
            break;
        }
        char *key = NULL, *value = NULL;
        if (!plumbSplitHeader(scan, &key, &value))
            return false;
        if (strcmp(key, "to") == 0)
        {
            if (request->to != NULL)
                return false;
            request->to = value;
        }
        else if (strcmp(key, "url") == 0)
        {
            if (request->url != NULL)
                return false;
            request->url = value;
        }
        else if (strcmp(key, "path") == 0)
        {
            if (request->path != NULL)
                return false;
            request->path = value;
        }
        else if (strcmp(key, "wdir") == 0)
        {
            if (haveWdir)
                return false;
            haveWdir = true;
            request->wdir = value;
        }
        else if (strcmp(key, "focus") == 0)
        {
            if (haveFocus || (strcmp(value, "yes") != 0 && strcmp(value, "no") != 0))
                return false;
            haveFocus = true;
            request->focus = strcmp(value, "yes") == 0;
        }
        else if (strcmp(key, "cursor") == 0 || strcmp(key, "line") == 0 ||
                 strcmp(key, "col") == 0)
        {
            if (!plumbDigits(value))
                return false;
            // any order, but each once: the combination is judged below
            if (key[0] == 'c' && key[1] == 'u')
            {
                if (cursor != NULL)
                    return false;
                cursor = value;
            }
            else if (key[0] == 'l')
            {
                if (line != NULL)
                    return false;
                line = value;
            }
            else
            {
                if (column != NULL)
                    return false;
                column = value;
            }
        }
        else
            return false; // a key the native request cannot carry
        if (last)
            break;
        scan = newline + 1;
    }

    // the position: a cursor alone, or a line with its column (defaulting
    // to 1); a cursor beside a line or column, or a column without a line,
    // is ambiguous and so rejected
    if (cursor != NULL)
    {
        if (line != NULL || column != NULL)
            return false;
        snprintf(request->position, sizeof(request->position), "+%s", cursor);
    }
    else if (line != NULL)
        snprintf(request->position, sizeof(request->position), "+%s:%s",
            line, column != NULL ? column : "1");
    else if (column != NULL)
        return false;

    if (request->to == NULL && request->url == NULL && request->path == NULL)
        return false;

    if (!haveWdir && path != NULL)
    {
        const char *slash = strrchr(path, '/');
        if (slash != NULL)
        {
            snprintf(request->dir, sizeof(request->dir), "%.*s",
                slash == path ? 1 : (int)(slash - path), path);
            request->wdir = request->dir;
        }
    }
    return true;
}
