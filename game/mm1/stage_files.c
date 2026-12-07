/* stage_files.c - Mega Man (MM1): loading a stage's files (.BIN overlay, .FRM graphics, .SCN map,
 * .BLK tiles) and hooking the overlay up to the engine.
 *
 * Plain C (docs/CONVERTING.md): mm1_load_blocks, mm1_load_stage_files and mm1_load_stage do the
 * work (files.h); the @lift functions are the routines for register code. DOS and the video
 * driver's tile loaders (through the game's table) are register code: they get the registers
 * the original has for them, and what they leave is what the routines leave. */
#include "overlay.h"
#include "menus.h"

#define file_name_off   V16(0x1222)     /* the file being loaded: its name's far pointer */
#define file_name_seg   V16(0x1224)
#define stage_file_seg  V16(0x1327)     /* the segment of stage_file_off */
#define BLK_TILE        0x80            /* a tile in a .BLK file, unpacked; then its mask: */
#define BLK_MASK        0x20
#define BLK_TILES       0x100
#define TILE_TABLES     0x400           /* the tile kinds, flags, damage and attributes (Mm1Tiles) */
#define OVERLAY_SIZE    0x4000
#define OVL_FRAMES      0x32            /* the overlay's frames, after its header */

/* the overlay's header (2FB0:0000): its entry points, then the game's far pointers it calls */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW { uint16_t off, seg; } Mm1FarPtr;
typedef struct GAME_VIEW {
    uint16_t entry[5];          /* start, break, touch, scroll, enemies (STAGE_START...) */
    Mm1FarPtr player, map, data;
    Mm1FarPtr queue, bar, tile, move_x, move_y, collide, sound;   /* the routines */
} Mm1OvlHeader;
GAME_VIEW_END
_Static_assert(sizeof(Mm1OvlHeader) == OVL_FRAMES, "Mm1OvlHeader");

/* the file header of a .SCN (file_header, 13 bytes): the map's width and height in tiles */
#define scn_width       V16(file_header)
#define scn_height      V16(file_header + 2)

/* write a three-letter extension after the dot of the stage's file name */
static void set_extension(const char *ext)
{
    for (int i = 0; i < 3; i++) SET8(stage_file_seg, (uint16_t)(stage_file_dot + 1 + i), (uint8_t)ext[i]);
}

/* open the stage's file with the extension ext (file_name_* say which); 1 if it opened */
static int open_stage_file(const char *ext)
{
    set_extension(ext);
    file_name_seg = stage_file_seg; file_name_off = stage_file_off;
    uint16_t handle;
    if (!mm1_dos_open(stage_file_seg, stage_file_off, &handle)) return 0;
    file_handle = handle;
    return 1;
}

/* the driver loads a tile or its mask (drv_load_tile, drv_load_mask) from file_buf to at:
   where the next one goes. The other registers are what unpacking left */
static uint16_t vid_load_tile(uint16_t slot, uint16_t at)
{
#if GAME_LIFT
    di = at;
    call_asm(V16(slot));
    return di;
#else
    if (slot == drv_load_tile) DRV_GET(drv_load_tile, at, load_tile(at));
    else DRV_GET(drv_load_mask, at, load_mask(at));
    return at;
#endif
}

/* load a .BLK file (seg:name): 256 tiles of 80h and 256 masks of 20h packed bytes, each handed
   to the video driver, then 400h bytes of tile tables. 0, or the error letter (exit_code) */
int mm1_load_blocks(uint16_t seg, uint16_t name)
{
    static const struct { uint16_t size, slot; } parts[2] = { { BLK_TILE, drv_load_tile }, { BLK_MASK, drv_load_mask } };
    file_name_seg = seg; file_name_off = name;
    uint16_t handle;
    if (!mm1_dos_open(seg, name, &handle)) return exit_code = 'O';
    file_handle = handle;
    int ok;
    for (int p = 0; p < 2; p++) {
        uint16_t at = 0;
        for (int n = 0; n < BLK_TILES; n++) {
            CHARGED(read_packed, ok = mm1_read_packed(SEG_CODE0, file_header, parts[p].size));
            if (!ok) goto failed;
            at = vid_load_tile(parts[p].slot, at);  /* to the card's format */
        }
    }
    CHARGED(read_packed, ok = mm1_read_packed(SEG_DATA0, TILES_AT, TILE_TABLES));
    if (!ok) goto failed;
    mm1_dos_close(file_handle);
    return 0;
failed:                                             /* not reached by the tests */
    exit_code = 'R';
    mm1_dos_close(file_handle);
    return 'R';
}

#if GAME_LIFT
// @lift 3274 near plain=mm1_load_blocks
/* ds:dx = the file name. cf on error */
void load_block_file(void)
{
    int error = mm1_load_blocks(ds, dx);
    if (error == 'O') { bx = file_handle; return; } /* cf from DOS */
    set_cf(error != 0);
}
#endif /* GAME_LIFT */

/* load the stage whose file name is at name (the code segment; dot: the dot in it): the .BIN
   overlay to 2FB0, the .FRM graphics, the .SCN map (and the row table for it) and the .BLK
   tiles. 0, or the error letter (exit_code) */
int mm1_load_stage_files(uint16_t name, uint16_t dot)
{
    stage_file_off = name;
    stage_file_dot = dot;
    if (!open_stage_file("BIN")) return exit_code = 'O';
    if (!mm1_dos_read(file_handle, SEG_STAGE_BUF, 0, OVERLAY_SIZE)) goto read_failed;
    mm1_dos_close(file_handle);
    ovl_loaded();                                   /* its routines in C from now on */

    set_extension("FRM");
    Mm1Loaded frm;
    CHARGED(load_sprites, frm = mm1_load_sprites(stage_file_seg, stage_file_off, SEG_STAGE_BUF, OVL_FRAMES,
                                                 SEG_GFX_BUF, 0xFF00));
    if (frm.error) return frm.error;

    if (!open_stage_file("SCN")) return exit_code = 'O';
    if (!mm1_dos_read(file_handle, SEG_CODE0, file_header, 0x0D)) goto read_failed;
    int ok;
    uint16_t cells = (uint16_t)((uint8_t)scn_width * (uint8_t)scn_height);
    CHARGED(read_packed, ok = mm1_read_packed(SEG_DATA0, MAP_AT, cells));
    if (!ok) goto read_failed;
    mm1_dos_close(file_handle);

    Mm1Screen *v = mm1_screen();
    v->width = scn_width;
    v->x_max = (uint16_t)((v->width - 20) << 4);   /* the camera's limits: 20 x 12 tiles shown */
    v->height = scn_height;
    v->y_max = (uint16_t)((v->height - 12) << 4);
    v->below = (uint16_t)(v->width * 12);
    for (int r = 0; r < 200; r++) map_row_start(r) = (uint16_t)(r * v->width);

    set_extension("BLK");
    return mm1_load_blocks(stage_file_seg, stage_file_off);
read_failed:                                        /* not reached by the tests */
    exit_code = 'R';
    mm1_dos_close(file_handle);
    return 'R';
}

#if GAME_LIFT
// @lift 3303 near plain=mm1_load_stage_files
/* bx = the name, cx = the dot. cf on error */
void load_stage_files(void)
{
    int error = mm1_load_stage_files(bx, cx);
    set_cf(error != 0);
}
#endif /* GAME_LIFT */

/* the stages' file names (code segment): the name and its dot */
static const struct { uint16_t name, dot; } stage_names[] = {
    { 0x12F5, 0x12FA },                             /* SECUR. */
    { 0x12FF, 0x1304 },                             /* SONIC. */
    { 0x1309, 0x130D },                             /* VOLT. */
    { 0x1312, 0x1316 },                             /* DYNA. */
    { 0x131B, 0x1320 },                             /* WILEY. */
};

/* load the stage stage_now says (the intro, Wily's, or the one picked on the stage select),
   hook its overlay up to the engine and put the player at its start. 0, or the error letter */
int mm1_load_stage(void)
{
    int s = stage_now == 0x40 ? 0 : stage_now == 0x80 ? 4 : stage_cursor == 0 ? 1 : stage_cursor == 6 ? 2 : 3;
    int error = mm1_load_stage_files(stage_names[s].name, stage_names[s].dot);
    if (error) return error;

    Mm1OvlHeader *h = (Mm1OvlHeader *)&cpu.memory[LIN(SEG_STAGE_BUF, 0)];
    /* the overlay's entry points for the engine... */
    for (int i = 0; i < 5; i++) V16(STAGE_START + 4 * i) = h->entry[i];
    /* ...and the engine's for the overlay */
    h->player = (Mm1FarPtr){ PLAYER, SEG_CODE0 };
    h->map = (Mm1FarPtr){ MAP_AT, SEG_DATA0 };
    h->data = (Mm1FarPtr){ 0, SEG_DATA0 };
    h->queue = (Mm1FarPtr){ 0x34DB, SEG_CODE0 };
    h->bar = (Mm1FarPtr){ V16(drv_bar), V16(drv_bar + 2) };
    h->tile = (Mm1FarPtr){ V16(drv_map_tile), V16(drv_map_tile + 2) };
    h->move_x = (Mm1FarPtr){ 0x388A, SEG_CODE0 };
    h->move_y = (Mm1FarPtr){ 0x39A1, SEG_CODE0 };
    h->collide = (Mm1FarPtr){ 0x44B5, SEG_CODE0 };
    h->sound = (Mm1FarPtr){ 0x3747, SEG_CODE0 };
    input_bits = 0; last_scancode = 0; screen_state = 0;
    auto_scroll = 0; door_tile = 0;
    REGS(ax = 1);                                   /* as the original has it: the overlay's start sees it */
    mm1_player_to_start(1);
    mm1_player()->energy = 0x20;
    return 0;
}

#if GAME_LIFT
// @lift 4BD9 near plain=mm1_load_stage
/* cf on error */
void load_stage(void)
{
    int error = mm1_load_stage();
    set_cf(error != 0);
}
#endif /* GAME_LIFT */
