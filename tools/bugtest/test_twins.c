/* Of scenery polygons laid over one another, the same one shows in every frame: the one like its surroundings. */
#include "../../game/src/portfar.c"
#include <assert.h>
#include <stdio.h>

static int solid = 1, tracing;
static uint32_t now = 1;
int PortTracing(void) { return tracing; }
int PortOriginalTrackIsNew(void) { return 0; }
int PortTextureSolid(int page, int clut, int left, int top, int right, int bottom) { return solid; }
static int shades;
/* Once `shades` is set, dark left of texel 64 and light from there on. */
int PortTextureTexel(int page, int clut, int u, int v) { return shades && u < 64 ? 0x1084 : 0x6318; }
uint32_t GteFrameNumber(void) { return now; }

static SVECTOR corners[4] = {{0, 0, 0}, {1000, 0, 0}, {0, 1000, 0}, {1000, 1000, 0}};

static void Place(Object *o, Skeleton *s, void *prims, int count, int x)
{
    memset(o, 0, sizeof(*o));
    memset(s, 0, sizeof(*s));
    s->relative.m[0][0] = s->relative.m[1][1] = s->relative.m[2][2] = 4096;
    s->relative.t[0] = x;
    o->skeleton = s;
    o->vertices = corners;
    o->vertexCount = 4;
    o->primitives = prims;
    o->primitiveCount = (short)count;
}

static FT3 Triangle(int a, int b, int c, int flag, int u)
{
    FT3 t = {0};
    t.type = TypeFT3;
    t.flag = (short)flag;
    t.coords[0] = (short)a; t.coords[1] = (short)b; t.coords[2] = (short)c;
    t.u0 = t.u2 = (char)u; t.u1 = (char)(u + 30); t.v2 = 30;
    t.colour.r = t.colour.g = t.colour.b = 128;
    return t;
}

/* Draws the given twins in that order; the one left showing, or 0 for both. */
static int Shows(int first, int second)
{
    u_long a = 7u << 24 | 5, b = 7u << 24 | 6;
    now++;
    PortTwinDrawn(first, &a);
    PortTwinDrawn(second, &b);
    assert((a & 0xFFFFFF) == 5 && (b & 0xFFFFFF) == 6);
    assert(a >> 24 || b >> 24);
    return a >> 24 && b >> 24 ? 0 : a >> 24 ? first : second;
}

int main(void)
{
    Object o[3];
    Skeleton s[3];
    FT3 one[3], two[3];
    FT4 quads[2] = {{0}};
    const int *a, *b, *c;

    one[0] = Triangle(0, 1, 2, SingleSided, 0);
    one[1] = Triangle(1, 3, 2, SingleSided, 0);
    one[2] = Triangle(0, 1, 3, Translucent, 0);
    two[0] = Triangle(1, 2, 0, SingleSided, 64); /* one[0] again, from another corner */
    two[1] = Triangle(1, 2, 3, SingleSided, 64); /* the back of one[1] */
    two[2] = Triangle(0, 1, 3, Translucent, 64);
    Place(&o[0], &s[0], one, 3, 5000);
    Place(&o[1], &s[1], two, 3, 5001);
    for (int i = 0; i < 2; i++) {
        quads[i].type = TypeFT4;
        for (int k = 0; k < 4; k++) quads[i].coords[k] = (short)k;
    }
    Place(&o[2], &s[2], quads, 2, -9000);
    o[0].next = &o[1];
    o[1].next = &o[2];

    PortTwinsFind(o);
    assert(!PortTwinsOf(&o[0])); /* only while the scenery is drawn */
    PortTwinsDrawing(1);
    a = PortTwinsOf(&o[0]); b = PortTwinsOf(&o[1]); c = PortTwinsOf(&o[2]);
    assert(a && b && c && a[0] && b[0] && c[0] && c[1]);
    assert(!a[1] && !b[1] && !a[2] && !b[2]);
    /* The later object, and an object's earlier polygon, whichever is drawn first. */
    assert(Shows(a[0], b[0]) == b[0] && Shows(b[0], a[0]) == b[0]);
    assert(Shows(c[0], c[1]) == c[0] && Shows(c[1], c[0]) == c[0]);

    /* Alone in a frame, the other shows. */
    u_long alone = 7u << 24;
    now++;
    PortTwinDrawn(a[0], &alone);
    assert(alone >> 24 == 7);

    /* Moved apart, both show. */
    s[1].relative.t[1] = 300;
    assert(Shows(a[0], b[0]) == 0);
    s[1].relative.t[1] = 0;

    /* Other texels with holes in them would let the one below through. */
    solid = 0;
    PortTwinsFind(o);
    assert(!PortTwinsOf(&o[0]) && !PortTwinsOf(&o[1]) && PortTwinsOf(&o[2]));
    solid = 1;

    /* A quad folded along its other diagonal is another shape. */
    quads[1].coords[0] = 1; quads[1].coords[1] = 3; quads[1].coords[2] = 0; quads[1].coords[3] = 2;
    PortTwinsFind(o);
    assert(PortTwinsOf(&o[0]) && !PortTwinsOf(&o[2]));

    /* The one like the polygon beside them, whichever the console had on top. */
    shades = 1;
    for (int i = 0; i < 2; i++) {
        one[1].u0 = one[1].u1 = one[1].u2 = (char)(i ? 70 : 10);
        PortTwinsFind(o);
        a = PortTwinsOf(&o[0]); b = PortTwinsOf(&o[1]);
        assert(Shows(a[0], b[0]) == (i ? b[0] : a[0]) && Shows(b[0], a[0]) == (i ? b[0] : a[0]));
    }
    /* ... and in its shade. */
    one[1].u0 = one[1].u1 = one[1].u2 = 70;
    one[1].colour.r = one[1].colour.g = one[1].colour.b = 20;
    PortTwinsFind(o);
    a = PortTwinsOf(&o[0]); b = PortTwinsOf(&o[1]);
    assert(Shows(a[0], b[0]) == a[0]);

    /* Two such pairs side by side are chosen together: the second has no other neighbour. */
    {
        static SVECTOR strip[5] = {{0, 0, 0}, {1000, 0, 0}, {0, 1000, 0}, {1000, 1000, 0}, {0, 2000, 0}};
        FT3 dark[3] = {Triangle(0, 1, 2, SingleSided, 0), Triangle(1, 3, 2, SingleSided, 0), Triangle(2, 3, 4, SingleSided, 0)};
        FT3 light[2] = {Triangle(1, 3, 2, SingleSided, 64), Triangle(2, 3, 4, SingleSided, 64)};

        Place(&o[0], &s[0], dark, 3, 0);
        Place(&o[1], &s[1], light, 2, 0);
        o[0].vertices = o[1].vertices = strip;
        o[0].vertexCount = o[1].vertexCount = 5;
        o[0].next = &o[1];
        PortTwinsFind(o);
        a = PortTwinsOf(&o[0]); b = PortTwinsOf(&o[1]);
        assert(Shows(b[0], a[1]) == a[1] && Shows(b[1], a[2]) == a[2]);
    }

    tracing = 1;
    PortTwinsFind(o);
    assert(!PortTwinsOf(&o[0]));
    puts("scenery polygons laid over one another keep one on top: OK");
    return 0;
}
