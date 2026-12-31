/* Retired ring slots must not retain geometry beyond the active history.
   JPEG tokens belong to slots and must survive geometry storage reuse. */
#define PORT_VERSION "test"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#include "../../platform/psx/framecap.c"
#include <assert.h>
#include <stdlib.h>
#include <unistd.h>
void RenderTrimMemory(void) {}
const char *PortDataFolder(void) { return ""; }
void PortLog(const char *format, ...) {}
int PortGameInfo(char *info, int size) { info[0] = 0; return 0; }
int portPal;
uint16_t psxVram[VRAM_HEIGHT][VRAM_WIDTH];
uint16_t psxVramHigh[VRAM_HEIGHT][VRAM_WIDTH];
uint64_t PortGameFrames(void) { return 0; }
PortConfig portConfig;
PortFlight portFlight;
PortSettings portSettings;
int PortLinkDownsample(void) { return -1; }
int PortLinkDownsampleStyle(void) { return -1; }
static int scale = 12;
int GpuScale(void) { return scale; }
int GpuShownMargin(int x, int w) { return 32; }
static int readBusy, readWait;
int GpuReadPictureBusy(int reader) { return readBusy; }
int GpuReadPictureDone(int reader, int wait, void (*use)(const uint8_t *, int, int, void *), void *user) { readWait = wait; return 0; }
int GpuReadPictureStart(int reader, int x, int y, int w, int h, int margin, int width, int height) { return 1; }
int PortShownFrames(void) { return 0; }
int main(void)
{
    SDL_setenv_unsafe("WIPEOUT_FRAMECAP", "1", 1);
    /* A small animated texture must not duplicate all of VRAM every frame. */
    int saved[90];
    for (int i = 0; i < 90; i++) {
        psxVram[0][0] = i;
        FrameCapVramChanged();
        saved[i] = TakeSnapshot();
        assert(saved[i] >= 0);
        if (i) {
            assert(snapshots[saved[i]].pages[0] != snapshots[saved[0]].pages[0]);
            for (size_t page = 1; page < VRAM_PAGES; page++)
                assert(snapshots[saved[i]].pages[page] == snapshots[saved[0]].pages[page]);
        }
    }
    for (int i = 0; i < 90; i++) {
        const uint16_t *pixels = FrameCapVram(saved[i]);
        assert(pixels && pixels[0] == i);
        for (size_t word = 1; word < sizeof(psxVram) / sizeof(uint16_t); word++) assert(!pixels[word]);
    }
    int shared = TakeSnapshot();
    assert(shared == saved[89] && snapshots[shared].users == 2);
    Release(shared);
    for (int i = 0; i < 90; i++) Release(saved[i]);
    assert(lastSnapshot == -1);
    FrameCapClear();
    assert(!snapshotPixels && decodedSnapshot == -1);
    /* Saved images leave RAM but decode identically when browsed again. */
    FrameCapFrame *imageFrame = NewFrame();
    imageFrame->vram = -1;
    imageFrame->shown = 1;
    imageFrame->pictureToken = 12345;
    imageFrame->pictureW = imageFrame->pictureH = 8;
    Job job = {.pixels = malloc(8 * 8 * 4), .w = 8, .h = 8,
               .slot = (int)(imageFrame - frames), .token = imageFrame->pictureToken};
    for (int i = 0; i < 8 * 8 * 4; i++) job.pixels[i] = i;
    Encode(&job);
    assert(FrameCapPictureReady(0));
    int width, height;
    uint8_t expected[8 * 8 * 3];
    memcpy(expected, FrameCapPicture(0, &width, &height), sizeof(expected));
    FrameCapFrame *same = NewFrame();
    same->vram = -1; same->shown = 1; same->pictureToken = 12346;
    same->pictureW = same->pictureH = 8;
    Job duplicate = {.pixels = malloc(8 * 8 * 4), .w = 8, .h = 8,
                     .slot = (int)(same - frames), .token = same->pictureToken};
    for (int i = 0; i < 8 * 8 * 4; i++) duplicate.pixels[i] = i;
    Encode(&duplicate);
    assert(imageFrame->jpeg == same->jpeg && encodedPictures[same - frames]->users == 2);
    char path[] = "/tmp/wipeout-framecap-XXXXXX";
    int fd = mkstemp(path); assert(fd >= 0); close(fd);
    assert(!SavePicture(imageFrame, "/nonexistent/wipeout-missing-dir/picture.jpg"));
    assert(imageFrame->jpeg);
    assert(SavePicture(imageFrame, path));
    assert(!imageFrame->jpeg && imageFrame->jpegSize > 0);
    assert(FrameCapPictureReady(0)); /* Disk-backed frames remain in the viewer. */
    assert(same->jpeg && !memcmp(expected, FrameCapPicture(1, &width, &height), sizeof(expected)));
    stbi_image_free(decodedPicture); decodedPicture = NULL;
    assert(!memcmp(expected, FrameCapPicture(0, &width, &height), sizeof(expected)));
    assert(width == 8 && height == 8 && SavePicture(imageFrame, path));
    assert(ProtectBackingPictures("/tmp"));
    assert(imageFrame->jpeg); /* loaded before an overlapping re-save */
    assert(SavePicture(imageFrame, path) && !imageFrame->jpeg);
    /* Saving must retain the complete binary inspection data and VRAM files. */
    char directory[] = "/tmp/wipeout-framecap-export-XXXXXX";
    assert(mkdtemp(directory));
    SDL_setenv_unsafe("WIPEOUT_FRAMECAP_DIR", directory, 1);
    psxVram[0][0] = 543;
    FrameCapVramChanged();
    imageFrame->vram = TakeSnapshot();
    current = (int)(imageFrame - frames);
    FrameCapPrim *exported = FrameCapAdd();
    exported->address = 0x12345678;
    Save();
    char exportedPath[256]; size_t exportedSize;
    SDL_snprintf(exportedPath, sizeof(exportedPath), "%s/frames.bin", directory);
    uint8_t *binary = SDL_LoadFile(exportedPath, &exportedSize);
    assert(binary && exportedSize == 12 + 2 * 52 + 244);
    assert(!memcmp(binary, "XLFC", 4) && binary[8] == 2 && binary[52] == 1);
    SDL_free(binary); remove(exportedPath);
    SDL_snprintf(exportedPath, sizeof(exportedPath), "%s/vram_%d.bin", directory, imageFrame->vram);
    uint16_t *vram = SDL_LoadFile(exportedPath, &exportedSize);
    assert(vram && exportedSize == sizeof(psxVram) && vram[0] == 543);
    SDL_free(vram); remove(exportedPath);
    for (int i = 0; i < 2; i++) {
        SDL_snprintf(exportedPath, sizeof(exportedPath), "%s/picture_%03d.jpg", directory, i);
        assert(!frames[(first + i) % FRAMES].jpeg);
        remove(exportedPath);
    }
    SDL_snprintf(exportedPath, sizeof(exportedPath), "%s/info.json", directory);
    remove(exportedPath); rmdir(directory);
    SDL_unsetenv_unsafe("WIPEOUT_FRAMECAP_DIR");
    remove(path);
    FrameCapClear();
    /* Duplicate readbacks join one in-flight job without losing frame tokens.
       Recycled slots must never receive the old job's pixels. */
    RawPicture *raw = calloc(1, sizeof(*raw));
    raw->pixels = calloc(8 * 8, 4); raw->width = raw->height = 8;
    raw->users = 2; lastRawPicture = raw;
    FrameCapFrame *pending[3];
    for (int i = 0; i < 3; i++) {
        pending[i] = NewFrame(); pending[i]->vram = -1;
        pending[i]->pictureToken = 200 + i;
        ShareRawPicture(pending[i], raw);
    }
    pending[2]->pictureToken++; /* the slot has been replaced */
    Job sharedJob = {.pixels = raw->pixels, .w = 8, .h = 8,
                     .slot = (int)(pending[0] - frames), .token = 200, .raw = raw};
    Encode(&sharedJob);
    assert(pending[0]->jpeg && pending[0]->jpeg == pending[1]->jpeg && !pending[2]->jpeg);
    assert(!pendingPictures[pending[2] - frames].raw);
    assert(raw->users == 1 && raw->encoded->users == 3);
    ShareRawPicture(pending[2], raw); /* completed work is reusable immediately */
    assert(pending[2]->jpeg == pending[0]->jpeg);
    FrameCapClear(); assert(!lastRawPicture);
    /* Overload cannot wait on an encoder. Preview admission must leave the
       frame's geometry available and reset when its ring slot is reused. */
    FrameCapFrame *busy = NewFrame(); busy->vram = -1; busy->pictureToken = 900;
    current = readSlot = (int)(busy - frames); readToken = 900;
    FrameCapAdd()->address = 0x4567;
    uint8_t busyPixels[8 * 8 * 4] = {0};
    workerCount = 1; jobCount = JOBS;
    ReadBack(busyPixels, 8, 8, NULL);
    assert(readSlot == -1 && FrameCapPictureSkipped(0));
    assert(busy->count == 1 && busy->prims[0].address == 0x4567 && !busy->jpeg);
    jobCount = workerCount = 0; FrameCapClear();
    assert(!FrameCapPictureSkipped(0));
    /* An unfinished GPU ticket also cannot block normal capture admission. */
    FrameCapFrame *gpuBusy = NewFrame(); gpuBusy->vram = -1;
    readBusy = 1; readSlot = 7;
    TakePicture(gpuBusy, 0, 0, 320, 240);
    assert(!readWait && FrameCapPictureSkipped(0) && readSlot == 7);
    readBusy = 0; readSlot = -1; FrameCapClear();
    FrameCapDisplayEnabled(0);
    FrameCapTable(0, 0, 0, 0, 320, 240);
    assert(!count && !FrameCapAdd());
    FrameCapDisplayEnabled(1);
    FrameCapTable(0, 0, 0, 0, 320, 240);
    assert(count == 1 && FrameCapAdd());
    FrameCapDisplayEnabled(0);
    assert(!FrameCapAdd());
    FrameCapDisplayEnabled(1);
    FrameCapTable(0, 256, 0, 256, 320, 240);
    assert(count == 2 && FrameCapFrameAt(1)->count == 0);
    assert(!FrameCapPictureReady(0)); /* Unshown draws cannot enter the picture viewer. */
    FrameCapClear();
    for (int n = 0; n < FRAMES * 3; n++) {
        FrameCapFrame *f = NewFrame();
        f->vram = -1;
        current = (int)(f - frames);
        FrameCapPrim *p = FrameCapAdd();
        assert(p && p->serial == 0);
        p->address = (uint64_t)n;
        int allocated = 0;
        for (int i = 0; i < FRAMES; i++) allocated += frames[i].prims != NULL;
        assert(allocated == count && count <= Capacity());
    }
    /* Shrinking the history releases the excess, including inactive slots. */
    portSettings.recordRate = 30;
    FrameCapFrame *f = NewFrame(); f->vram = -1;
    assert(count == 90);
    int allocated = 0;
    for (int i = 0; i < FRAMES; i++) allocated += frames[i].prims != NULL;
    assert(allocated == 90);
    portSettings.downsample = 1;
    portSettings.downsampleStyle = DOWNSAMPLE_BOX;
    TakePicture(f, 0, 0, 320, 240);
    assert(f->pictureW == 384 && f->pictureH == GPU_LINES && f->pictureScale == 1);
    portSettings.downsampleStyle = DOWNSAMPLE_ADAPTIVE;
    TakePicture(f, 0, 0, 320, 240);
    assert(f->pictureW == 4608 && f->pictureH == GPU_LINES * 12 && f->pictureScale == 12);
    portSettings.downsampleStyle = DOWNSAMPLE_BOX;
    portSettings.downsample = 0;
    TakePicture(f, 0, 0, 320, 240);
    assert(f->pictureScale == 12);
    current = (int)(f - frames);
    f->shown = 0;
    DropUnfinished();
    assert(count == 89);
    FrameCapClear();
    assert(!count);
    for (int i = 0; i < FRAMES; i++) assert(!frames[i].prims);
    /* Live inspection tracks both display pages independently of the
       recorder, including repeated fields and interpolated frames. */
    scale = 1;
    portFlight.active = portFlight.pixels = 1;
    FrameCapTable(0, 0, 0, 0, 320, 240);
    FrameCapTable(0, 0, 0, 0, 320, 240); /* second table, same frame */
    assert(collecting);
    FrameCapShown(0, 0, 320, 240);
    FrameCapTable(0, 256, 0, 256, 320, 240);
    FrameCapPrim *fill = FrameCapAdd();
    fill->kind = FRAMECAP_FILL;
    fill->v[0].y = 256;
    fill->v[1].x = 320;
    fill->v[1].y = 496;
    FrameCapTagRecord(fill);
    FrameCapShown(0, 256, 320, 240);
    FrameCapViewerPresent(0, 256, 320, 240);
    assert(FrameCapInspection() && inspection->count == 1);
    FrameCapHit hit;
    assert(FrameCapInspectPixel(32, 0, &hit, 1) == 1);
    assert(FrameCapInspectPixel(31, 0, &hit, 1) == 0);
    FrameCapTable(0, 0, 0, 0, 320, 240);
    FrameCapPrim *next = FrameCapAdd();
    assert(next && !collecting->count);
    next->kind = FRAMECAP_FILL;
    FrameCapTagRecord(next);
    FrameCapShown(0, 0, 320, 240);
    FrameCapViewerPresent(0, 256, 320, 240);
    assert(FrameCapInspectPixel(32, 0, &hit, 1) == 1);
    FrameCapViewerPresent(0, 0, 320, 240);
    assert(inspection->areaY == 0 && inspection->count == 1);
    assert(FrameCapInspectPixel(32, 0, &hit, 1) == 0);
    int savedIndex = current, recorded = count;
    assert(FrameCapBetween(.5f, 0, 256, 0, 256, 320, 240));
    assert(current == -1 && FrameCapAdd());
    FrameCapBetweenShown(0, 256, 320, 240);
    FrameCapViewerPresent(0, 256, 320, 240);
    assert(current == savedIndex && count == recorded);
    assert(inspection->areaY == 256 && inspection->count == 1);
    assert(FrameCapInspectPixel(32, 0, &hit, 1) == 0);
    portFlight.pixels = 0;
    FrameCapTable(0, 0, 0, 0, 320, 240);
    assert(!FrameCapInspection());
    FrameCapClear();

    /* Pick a sprite through another billboard's transparent centre, keeping
       the individual face even when both belong to the same scenery group. */
    char group[] = "trees", packets[2];
    FrameCapTag(packets, packets+1, "sprite", group, 3);
    FrameCapTag(packets+1, packets+2, "sprite", group, 4);
    portFlight.picking = 1;
    portFlight.pickX = portFlight.pickY = 2;
    FrameCapPrim sprite = {.kind=FRAMECAP_POLYGON, .count=3, .draw={.textured=1, .depth=2, .semi=-1}};
    sprite.v[1].x = sprite.v[2].y = 10;
    for (int i=0; i<3; i++) {
        sprite.v[i].w = 2000;
        sprite.v[i].a = 255;
    }
    psxVram[0][0] = 0x7fff;
    sprite.address = (uintptr_t)packets;
    FrameCapInspect(&sprite, 0, 0);
    assert(portFlight.nearest.sprite && portFlight.nearest.face == 3);
    sprite.address = (uintptr_t)(packets+1);
    psxVram[0][0] = 0;
    for (int i=0; i<3; i++) sprite.v[i].w = 1000;
    FrameCapInspect(&sprite, 0, 0);
    assert(portFlight.nearest.face == 3);
    psxVram[0][0] = 0x7fff;
    FrameCapInspect(&sprite, 0, 0);
    assert(portFlight.nearest.face == 4);
    puts("recording reuses active history storage and retains effective image resolution: OK");
    return 0;
}
