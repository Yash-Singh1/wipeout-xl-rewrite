/* How Wipeout 64 draws its tracks and scenery, for the port's renderer (platform/original.c reads it from the
   cartridge's files, game/src/portorig.c hands it on, game/src/objdraw.c and platform/psx/libgpu.c draw by it).

   The N64 multiplies a texture by its polygon's colour, 255 leaving the texture as it is, where the PlayStation's
   128 does. Its scenery repeats and mirrors textures across a polygon, and its steam and flames are blended over
   what is behind them with an opacity of each corner's own. */
#ifndef PORT_N64LOOK_H
#define PORT_N64LOOK_H

/* Texture page bits of the port's own. */
#define N64_PAGE_SHADE 0x2000    /* the packet's colours are the N64's: 255 is the texture's own */
#define N64_PAGE_MATERIAL 0x4000 /* a gouraud packet whose third corner's spare halfword is its material's number */

/* Primitive flags of the port's own, in the scene files made for the game. */
#define N64_PRIM 0x4000          /* drawn as the N64 draws it */
#define N64_PRIM_MATERIAL 0x2000 /* ... by the material whose number is in pad1, its coordinates the file's */

/* What a coordinate does beyond the texture's edge. */
enum { N64_CLAMP, N64_REPEAT, N64_MIRROR };

typedef struct N64Material {
    int texture;                /* its number among the scene's */
    int x, y, w, h;             /* the texture in its page */
    int across, down;           /* the coordinates' multipliers */
    int edgeX, edgeY;           /* N64_CLAMP ... */
    int blended;                /* drawn over the scene with the corners' opacity, filtered */
    unsigned char alpha[4];
} N64Material;

/* GpuDrawState carries a material in its spare bits, so that recordings keep their layout: the texture's place in
   the window fields (mask: x, y; offset: w, h) and its edges above the dither bit. */
#define N64_TILE(edgeX, edgeY) (0x100 | (edgeX) << 4 | (edgeY) << 6)
#define N64_TILED(dither) (((dither) & 0x100) != 0)
#define N64_EDGE_X(dither) ((dither) >> 4 & 3)
#define N64_EDGE_Y(dither) ((dither) >> 6 & 3)
#define N64_SEMI 5 /* GpuDrawState.semi: blended by the corners' opacity */

static inline int N64Wrap(int at, int size, int edge)
{
    if (edge == N64_CLAMP) return at < 0 ? 0 : at >= size ? size - 1 : at;
    if (edge == N64_MIRROR) {
        at &= 2 * size - 1;
        return at < size ? at : 2 * size - 1 - at;
    }
    return at & (size - 1);
}

/* libgpu.c: forgets the materials (and, on, reads the page bits above); adds one and gives its number, or -1. */
void PortN64Materials(int on);
int PortN64Material(const N64Material *material);

/* original.c: material `number` of the chosen track's scene, without its place. 0 when there is none. */
int PortOriginalMaterial(int number, N64Material *material);

#endif
