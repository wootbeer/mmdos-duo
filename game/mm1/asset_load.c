/* asset_load.c - Mega Man: reading pictures (.STA) and sprite files (.FRM), run-length packed.
 *
 * Plain C (docs/CONVERTING.md): mm1_read_packed, mm1_load_picture and mm1_load_sprites do the
 * work (files.h); the @lift functions are the routines for register code. The video driver's
 * loaders that take each row or sprite are register code reached through the game's table:
 * they get the registers the original has at that point (what unpacking leaves), and keep some. */
#include <stddef.h>
#include "vdrv.h"
#include "files.h"

#define PICTURE_ROWS    192
#define PICTURE_ROW     0xA0            /* bytes of a picture row: 4 planes of 40 */
#define PACK_REPEAT     0x80            /* a count byte with this: repeat the next byte */

/* what unpacking did, and the registers it leaves */
typedef struct {
    uint8_t ok;
    uint16_t at;                /* where it stopped (past the end if a run went over) */
    uint16_t end;               /* where it was to stop */
    uint16_t count;             /* cx: the last read's or copied run's length, 0 after a repeated one */
    uint16_t last;              /* dx: where the last read went */
} Unpacked;

/* unpack n bytes of the open file to seg:at. Packing: a count byte c, then c+1 bytes as they
   are if c < 80h, else one byte to repeat 101h-c times. (The time: the original's
   instructions, 26 a copied run, 30 and 3 a byte a repeated one) */
static Unpacked unpack(uint16_t seg, uint16_t at, uint16_t n)
{
    Unpacked u = { .at = at, .end = (uint16_t)(at + n) };
    spend(1 + 3);
    do {
        u.last = u.at; u.count = 1;
        if (!mm1_dos_read(file_handle, seg, u.at, 1)) return u;
        uint8_t c = M8(seg, u.at);
        if (!(c & PACK_REPEAT)) {
            spend(26);
            u.count = (uint16_t)(c + 1);
            u.at += u.count;
            if (!mm1_dos_read(file_handle, seg, u.last, u.count)) return u;
        } else {
            u.count = c;
            if (!mm1_dos_read(file_handle, seg, u.at, 1)) return u;
            uint16_t times = (uint16_t)(0x100 - c);
            spend(30 + 3 * times);
            uint8_t b = M8(seg, u.at);
            u.at++;
            for (; times; times--) SET8(seg, u.at++, b);
            u.count = 0;
        }
    } while (u.at < u.end);
    u.ok = 1;
    return u;
}

#if GAME_LIFT
/* the registers read_packed leaves: ds = es = the segment, si where it stopped, ax the end,
   cx and dx from the last read or run, bx the handle; cf on a read error, else zf = it
   stopped at the end */
static void unpacked_regs(uint16_t seg, const Unpacked *u)
{
    ds = seg; es = seg;
    si = u->at; ax = u->end;
    cx = u->count; dx = u->last;
    bx = file_handle;
    if (u->ok) flags_sub16(u->at, u->end);
    set_cf(!u->ok);
}
#endif /* GAME_LIFT */

/* unpack n bytes of the open file to seg:at, leaving the registers as read_packed does (the
   driver's loaders run after it and see them). 1 if read */
int mm1_read_packed(uint16_t seg, uint16_t at, uint16_t n)
{
    Unpacked u = unpack(seg, at, n);
    REGS(unpacked_regs(seg, &u));
    return u.ok;
}

#if GAME_LIFT
// @lift 1898 near timed plain=mm1_read_packed
/* unpack ax bytes from the file to es:si: cf on a read error; si past the end, ax = the end,
   ds = es */
void read_packed(void)
{
    mm1_read_packed(es, si, ax);
}
#endif /* GAME_LIFT */

/* the driver puts the picture row in file_buf onto the screen at load_ptr (row: the rows
   left, in di as the original has it) */
static void vid_load_row(uint16_t row)
{
#if GAME_LIFT
    di = row;
    call_asm(V16(drv_load_row));
#else
    (void)row;
    DRV(drv_load_row, load_row());
#endif
}

/* load a picture (192 rows) from the file named at seg:name onto the screen, a row at a time
   through the driver. 0, or the error letter (load_error). The file's handle is not kept: the
   reads and the close use the last file's (DOS gives the same one back) */
int mm1_load_picture(uint16_t seg, uint16_t name)
{
    file_name_seg = seg; file_name_off = name;
    uint16_t handle;                                /* not kept */
    if (!mm1_dos_open(seg, name, &handle)) return load_error = 'O';
    load_ptr = 0;
    for (uint16_t row = PICTURE_ROWS; row; row--) {
        if (!mm1_read_packed(game_dseg, file_buf, PICTURE_ROW)) {
            load_error = 'R';                       /* not reached by the tests */
            mm1_dos_close(file_handle);
            return 'R';
        }
        vid_load_row(row);
    }
    mm1_dos_close(file_handle);
    return 0;
}

#if GAME_LIFT
// @lift 3107 near plain=mm1_load_picture
/* ds:dx = the file name. cf on error; di = 0 */
void load_picture(void)
{
    int error = mm1_load_picture(ds, dx);
    if (error == 'O') return;                       /* cf from DOS */
    if (!error) { di = 0; set_zf(1); }
    set_cf(error != 0);
}
#endif /* GAME_LIFT */

/* the driver turns the sprite just read at seg:load_ptr into its format. The rig's registers are
   the original's: what unpacking left (ds = seg), es:di = the frame, si = the sprites left */
static void vid_prep_sprite(uint16_t seg, uint16_t fseg, uint16_t frame, uint16_t left)
{
#if GAME_LIFT
    (void)seg;                                      /* ds, as unpacking left it */
    es = fseg; di = frame; si = left;
    call_asm(V16(drv_prep_sprite));
#else
    (void)fseg; (void)frame; (void)left;
    DRV(drv_prep_sprite, prep_sprite(seg));
#endif
}

/* load the sprite file named at seg:name to segment to (room bytes free there), filling in the
   frames at fseg:frames (Mm1Frame: the width, data and data_seg). The file starts with the
   number of sprites; each has its cols and rows, then packed data (5 bytes per 8 pixels: mask
   and 4 planes) that the driver converts. Each sprite gets a header (Mm1SpriteData) */
Mm1Loaded mm1_load_sprites(uint16_t seg, uint16_t name, uint16_t fseg, uint16_t frames,
                           uint16_t to, uint16_t room)
{
    Mm1Loaded r = { 0, frames };
    file_name_seg = seg; file_name_off = name;
    load_seg = to; load_limit = room;
    load_ptr = 0;
    uint16_t handle;
    if (!mm1_dos_open(seg, name, &handle)) { r.error = load_error = 'O'; return r; }
    file_handle = handle;
    if (!mm1_dos_read(file_handle, game_dseg, file_buf, 2)) goto read_error;
    uint16_t left = V16(file_buf);                  /* the number of sprites */
    uint16_t width_at = (uint16_t)(frames + offsetof(Mm1Frame, width));   /* the original's di */
    do {
        if (!mm1_dos_read(file_handle, to, load_ptr, 2)) goto read_error;  /* cols, rows */
        uint16_t at = load_ptr;
        Mm1SpriteData *d = (Mm1SpriteData *)&cpu.memory[LIN(to, at)];
        load_ptr += sizeof(Mm1SpriteData);
        Mm1Frame *f = mm1_frame(fseg, (uint16_t)(width_at - offsetof(Mm1Frame, width)));
        f->data = at; f->data_seg = to;
        f->width = (uint8_t)(d->units << 3);
        load_cols = d->units;
        load_rows = d->rows;
        uint16_t units = (uint16_t)(d->units * d->rows);
        d->size = (uint16_t)(units * 5);
        d->mirrored = 0;
        load_units = units;
        if (!mm1_read_packed(to, load_ptr, d->size)) goto read_error;
        vid_prep_sprite(to, fseg, width_at, left);
        width_at += FRAME_SIZE;
    } while (--left);
    r.frames_end = (uint16_t)(width_at - offsetof(Mm1Frame, width));
    load_error = 'V';
    if (load_ptr >= load_limit) r.error = 'V';     /* no room: not reached by the tests */
    mm1_dos_close(file_handle);
    return r;
read_error:                                         /* not reached by the tests */
    r.error = load_error = 'R';
    mm1_dos_close(file_handle);
    return r;
}

#if GAME_LIFT
// @lift 3165 near plain=mm1_load_sprites
/* ds:dx = the file name, ax = the segment, cx = the room, es:di = the frames. cf on error;
   si = 0, di = the width field of the frame after the last */
void load_sprites(void)
{
    uint16_t fseg = es;
    Mm1Loaded r = mm1_load_sprites(ds, dx, fseg, di, ax, cx);
    if (r.error == 'O') return;                     /* cf from DOS */
    if (!r.error) {
        es = fseg; si = 0; di = (uint16_t)(r.frames_end + offsetof(Mm1Frame, width));
        set_zf(0);                                  /* "cmp load_ptr, load_limit": below */
    }
    set_cf(r.error != 0);
}
#endif /* GAME_LIFT */
