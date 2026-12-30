/* Host test for the script's plumb path end to end, no device required: the
 * script's message translated by adapter/plumb.h and dispatched through the
 * real SolarOS plumb dispatcher (solar_os_plumb_dispatch), on the same fake
 * filesystem and session setup as SolarOS's own host tests. cc
 * -I<solar_os>/src/services -I<solar_os>/include plumb_dispatch_test.c
 * <solar_os>/src/services/solar_os_plumb.c -o plumb_dispatch_test */
#include "../adapter/plumb.h"

#include "solar_os_plumb.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#define TEST_FS_MAX 40
#define TEST_FS_DATA_MAX 4096

typedef struct
{
    char path[256];
    char data[TEST_FS_DATA_MAX];
    size_t length;
} testFsFile;

static testFsFile testFiles[TEST_FS_MAX];
static size_t testFileCount;

static testFsFile *testFsFind(const char *path)
{
    for (size_t i = 0; i < testFileCount; i++)
        if (!strcmp(testFiles[i].path, path))
            return &testFiles[i];
    return NULL;
}

static int testFsWrite(void *user, const char *path, const char *data, size_t length)
{
    (void)user;
    if (path == NULL || path[0] != '/')
        return SOLAR_OS_PLUMB_ERR_IO;
    testFsFile *file = testFsFind(path);
    if (file == NULL)
    {
        assert(testFileCount < TEST_FS_MAX);
        file = &testFiles[testFileCount++];
        snprintf(file->path, sizeof(file->path), "%s", path);
    }
    assert(length < sizeof(file->data));
    memcpy(file->data, data, length);
    file->data[length] = 0;
    file->length = length;
    return SOLAR_OS_PLUMB_OK;
}

static int testFsRemove(void *user, const char *path)
{
    (void)user;
    for (size_t i = 0; i < testFileCount; i++)
        if (!strcmp(testFiles[i].path, path))
        {
            memmove(&testFiles[i], &testFiles[i + 1],
                (testFileCount - i - 1) * sizeof(testFiles[0]));
            testFileCount--;
            return SOLAR_OS_PLUMB_OK;
        }
    return SOLAR_OS_PLUMB_ERR_NOT_FOUND;
}

static int testFsMkdir(void *user, const char *path)
{
    (void)user;
    if (path == NULL || path[0] != '/' || testFsFind(path) != NULL)
        return SOLAR_OS_PLUMB_OK;
    assert(testFileCount < TEST_FS_MAX);
    testFsFile *file = &testFiles[testFileCount++];
    snprintf(file->path, sizeof(file->path), "%s", path);
    return SOLAR_OS_PLUMB_OK;
}

static unsigned testSessionsStarted;
static char testFirstArg[256], testSecondArg[32];

static solar_os_plumb_session_state_t testSessionState(void *user, const char *target)
{
    (void)user;
    (void)target;
    return SOLAR_OS_PLUMB_SESSION_NONE;
}

static solar_os_plumb_create_result_t testSessionCreate(void *user,
    const char *target, const char *romPath, const char *const *argv, size_t argc)
{
    (void)user;
    (void)romPath;
    snprintf(testFirstArg, sizeof(testFirstArg), "%s", argc > 0 ? argv[0] : "");
    snprintf(testSecondArg, sizeof(testSecondArg), "%s", argc > 1 ? argv[1] : "");
    testSessionsStarted++;
    printf("  launched %s with \"%s\" \"%s\"\n", target, testFirstArg, testSecondArg);
    return SOLAR_OS_PLUMB_CREATE_OK;
}

static const solar_os_plumb_io_t testIo = {
    .write = testFsWrite,
    .remove = testFsRemove,
    .mkdir = testFsMkdir,
    .rom_slug = NULL,
};

static const solar_os_plumb_sessions_t testSessions = {
    .state_of = testSessionState,
    .create = testSessionCreate,
};

static solar_os_plumb_table_t table;
static solar_os_plumb_workspace_t work;
static solar_os_plumb_t plumb;

static void setup(const char *config)
{
    uint8_t key = 0;
    testFileCount = 0;
    testSessionsStarted = 0;
    assert(solar_os_plumb_configure(config, strlen(config), &table, &key));
    plumb.io = &testIo;
    plumb.sessions = &testSessions;
    plumb.table = &table;
}

/* what main.cpp's scriptPlumb does: translate, then dispatch */
static bool post(const char *scriptPath, const char *message, char *target, size_t targetCap)
{
    plumbRequest request;
    char buffer[PLUMB_MESSAGE_MAX + 1];
    if (!plumbParseRequest(scriptPath, message, buffer, sizeof(buffer), &request))
        return false;
    const solar_os_plumb_request_v1_t native = {
        .to = request.to,
        .url = request.url,
        .path = request.path,
        .wdir = request.wdir,
        .position = request.position[0] != 0 ? request.position : NULL,
        .body = request.body,
        .body_length = request.bodyLength,
        .focus = request.focus,
    };
    solar_os_plumb_result_v1_t result;
    const bool delivered = solar_os_plumb_dispatch(&plumb, &native, &result, &work) ==
            SOLAR_OS_PLUMB_OK &&
        result.verdict == SOLAR_OS_PLUMB_DELIVERED;
    snprintf(target, targetCap, "%s", result.target);
    return delivered;
}

int main(void)
{
    printf("plumb_dispatch_test:\n");
    char target[16];

    /* a focused hand to the editor launches it with the resolved path */
    setup(solar_os_plumb_default_config);
    assert(post("/sdcard/scripts/demo.sc", "to: edit\npath: plumb.sc\nfocus: yes\n",
        target, sizeof(target)));
    assert(!strcmp(target, "edit"));
    assert(testSessionsStarted == 1);
    assert(!strcmp(testFirstArg, "/sdcard/scripts/plumb.sc"));
    printf("  focus: yes -> %s with %s\n", target, testFirstArg);

    /* without focus, a command-line target is busy: the dispatcher stages
     * nothing, the script must ask for the display */
    assert(!post("/sdcard/scripts/demo.sc", "to: edit\npath: plumb.sc\n", target, sizeof(target)));
    assert(testSessionsStarted == 1);
    printf("  no focus on a command-line target -> dropped busy\n");

    /* the default routes: the extension picks the editor, the position
     * rides along as the target's argument convention */
    assert(post("/sdcard/scripts/demo.sc", "path: notes/todo.md\nline: 32\nfocus: yes\n",
        target, sizeof(target)));
    assert(!strcmp(target, "edit"));
    assert(!strcmp(testFirstArg, "/sdcard/scripts/notes/todo.md"));
    assert(!strcmp(testSecondArg, "+32:1"));
    printf("  extension route -> %s with %s %s\n", target, testFirstArg, testSecondArg);

    /* a target with an open-file directory takes the message staged, body
     * included, without taking the display */
    setup("target notes /sdcard/.apps/notes\n");
    assert(post("/sdcard/scripts/demo.sc", "to: notes\npath: todo.md\n\nshopping\n",
        target, sizeof(target)));
    assert(!strcmp(target, "notes"));
    assert(testSessionsStarted == 0);
    const testFsFile *open = testFsFind("/sdcard/.apps/notes/open");
    assert(open != NULL);
    assert(!strcmp(open->data, "path:/sdcard/scripts/todo.md\n\nshopping\n"));
    printf("  staged open request (%zu bytes) for %s\n", open->length, target);

    /* a URL rides by its scheme; an unknown destination drops honestly */
    setup(solar_os_plumb_default_config);
    assert(post("/x/demo.sc", "url: https://example.org/\nfocus: yes\n", target, sizeof(target)));
    assert(!strcmp(target, "web"));
    assert(!strcmp(testFirstArg, "https://example.org/"));
    printf("  url scheme -> %s\n", target);
    assert(!post("/x/demo.sc", "path: /x.bin\n", target, sizeof(target)));
    printf("  unresolvable -> dropped as %s\n", target);

    printf("plumb_dispatch_test: ok\n");
    return 0;
}
