/* level_files.c - Mega Man 3: unpacking the level files (B13B-B6B6): the file buffer, LZW
 * (12-bit codes), and loading pictures, sprites, tiles, the map and the objects.
 *
 * Plain C (docs/CONVERTING.md): each routine's work is a function with parameters and a result;
 * the @lift function after it is the routine for register code. The stage flow reaches the
 * loaders (picture_load, sprites_load, tiles_load, map_load) through call_asm, so those wrappers
 * are checked and exact; the rest only this file calls. The loaders hand each decoded row, image
 * or tile to the video driver (register code): right before that call they set the registers
 * the original has there, so the driver gets, and leaves, what it does in the original.
 *
 * A level file is read whole into file_buf_seg (level_file_load, disk_errors.c). When it is
 * shorter than its contents say, the byte readers go to the fatal-error screen, which never
 * comes back (level_file_fatal). The file reader's routines are called inside CHARGED, as they
 * were through call_asm before: they charge their own time. */
#include "level_files.h"

/* ---- the file buffer ---- */

static inline uint8_t file_buf_at(uint16_t pos) { return M8(file_buf_seg, pos); }

/* the next byte of the file */
uint8_t file_next_byte(void)
{
    if (file_left < 1) { spend(4); level_file_fatal(FILE_ERR_SHORT); return 0; }
    spend(13);
    uint8_t b = file_buf_at(file_pos);
    file_pos++;
    file_left--;
    return b;
}

#if GAME_LIFT
// @lift B13B near timed plain=file_next_byte
/* al = next byte of the file, ah = 0 */
void file_byte(void)
{
    ax = file_next_byte();
    set_zf(file_left == 0); set_cf(0);
}
#endif /* GAME_LIFT */

/* the next word of the file */
uint16_t file_next_word(void)
{
    if (file_left < 2) { spend(4); level_file_fatal(FILE_ERR_SHORT); return 0; }
    spend(12);
    uint16_t w = M16(file_buf_seg, file_pos);
    file_left -= 2;
    file_pos += 2;
    return w;
}

#if GAME_LIFT
// @lift B168 near timed plain=file_next_word
/* ax = next word of the file */
void file_word(void)
{
    ax = file_next_word();
    set_zf(file_left == 0); set_cf(0);
}
#endif /* GAME_LIFT */

/* copy the next n bytes of the file to seg:off */
void file_copy_to(uint16_t seg, uint16_t off, uint16_t n)
{
    if (file_left < n) { level_file_fatal(FILE_ERR_SHORT); return; }
    for (uint16_t i = 0; i < n; i++) SET8(seg, (uint16_t)(off + i), file_buf_at((uint16_t)(file_pos + i)));
    file_left -= n;
    file_pos += n;
}

#if GAME_LIFT
// @lift B194 near plain=file_copy_to
/* not reached by the tests (only rle_unpack uses it) */
/* copy the next ax bytes of the file to es:di (di moves on) */
void file_copy(void)
{
    file_copy_to(es, di, ax);
    di += ax;
    set_zf(file_left == 0); set_cf(0);
}

/* one run of run-length code to seg:*off (moved on): n < 80h copies n+1 bytes, else the next
   byte repeats 101h-n times. Returns what the original leaves in ax: the count copied, or the
   byte repeated */
static uint16_t rle_run(uint16_t seg, uint16_t *off)
{
    uint8_t n;
    CHARGED(file_byte, n = file_next_byte());
    if (!(n & 0x80)) {
        uint16_t k = (uint16_t)(n + 1);
        CHARGED(file_copy, file_copy_to(seg, *off, k));
        *off += k;
        return k;
    }
    uint16_t k = (uint16_t)((uint8_t)-n + 1);
    uint8_t b;
    CHARGED(file_byte, b = file_next_byte());
    while (k--) SET8(seg, (*off)++, b);
    return b;
}

// @lift B1C3 near
/* not reached by the tests: nothing in the game calls it */
/* unpack dx bytes of run-length code to es:di (di moves on, dx = the end, cx kept) */
void rle_unpack(void)
{
    uint16_t at = di, end = (uint16_t)(di + dx);
    do ax = rle_run(es, &at); while (at < end);
    di = at;
    dx = end;
    flags_cmp(di, dx);
}
#endif /* GAME_LIFT */

/* ---- LZW ---- */

Mm3LzwFlags lzw_flags;

/* push the string of code onto t's stack from *top on (last byte first), down to its first
   byte, which it returns (the time: the original's instructions, 9 a byte and 3) */
uint16_t lzw_string(Mm3LzwTable *t, uint16_t code, uint16_t *top)
{
    spend(3);
    while (code > 0xFF) {
        spend(9);
        t->stack[(*top)++] = t->suffix[code];
        code = t->prefix[code];
    }
    return code;
}

#if GAME_LIFT
// @lift B1F3 near timed plain=lzw_string
/* ax = the code, ds:si = the stack: ax = its first byte, si past the string, bx = twice the
   last code above FFh (if any) */
void lzw_unwind(void)
{
    Mm3LzwTable *t = lzw_table_in(ds);
    for (uint16_t c = ax; c > 0xFF; c = t->prefix[c]) bx = (uint16_t)(c << 1);
    uint16_t top = si;
    ax = lzw_string(t, ax, &top);
    si = top;
    flags_cmp16(ax, 0xFF);
}
#endif /* GAME_LIFT */

/* the next 12-bit code; the bits come from the top of the buffer (the time: the original's
   instructions, a shift a bit) */
uint16_t lzw_code_next(void)
{
    Mm3Lzw *z = mm3_lzw();
    while (z->bits <= 24) {
        spend(11 + 3 * (24 - z->bits));
        uint8_t b;
        CHARGED(file_byte, b = file_next_byte());
        z->buf |= (uint32_t)b << (24 - z->bits);
        z->bits += 8;
    }
    spend(104);
    uint16_t code = (uint16_t)(z->buf >> 20);
    z->buf <<= 12;
    z->bits -= 12;
    return code;
}

#if GAME_LIFT
// @lift B20A near timed plain=lzw_code_next
/* ax = the next code; cx = dx = 0 (the shift loops'); cf clear (there were more than 12 bits) */
void lzw_read_code(void)
{
    ax = lzw_code_next();
    dx = 0;
    cx = 0;
    set_cf(0);
    set_zf(mm3_lzw()->bits == 0);
}

#endif /* GAME_LIFT */

/* start unpacking */
void lzw_start(void)
{
    Mm3Lzw *z = mm3_lzw();
    z->bits = 0;
    z->buf = 0;
    z->next_code = LZW_FIRST_CODE;
    z->stack_n = LZW_NOTHING_YET;
}

#if GAME_LIFT
// @lift B261 near plain=lzw_start
void lzw_reset(void) { lzw_start(); }
#endif /* GAME_LIFT */

/* the next unpacked byte (the first code as it is, LZW_END at the end). The strings are built
   in lzw_out_seg (Mm3LzwTable). Sets lzw_flags. (The time: the original's instructions on each
   path) */
uint16_t lzw_byte(void)
{
    Mm3Lzw *z = mm3_lzw();
    Mm3LzwTable *t = lzw_table_in(lzw_out_seg);
    uint16_t v;
    spend(8 + 6);                               /* in and out */
    if (z->stack_n == LZW_NOTHING_YET) {        /* the first code is a byte */
        spend(5);
        z->stack_n = 0;
        v = lzw_code_next();
        z->prev = v;
        z->first = v;
        lzw_flags.cf = 0; lzw_flags.zf = z->bits == 0;
    } else if (z->stack_n != 0) {               /* more of the last string */
        spend(7);
        z->stack_n--;
        v = t->stack[z->stack_n];
        lzw_flags.cf = 0; lzw_flags.zf = z->stack_n == 0;
    } else {
        spend(5);
        v = lzw_code_next();
        if (v == LZW_END) {
            lzw_flags.cf = 0; lzw_flags.zf = 1;
            return v;
        }
        spend(5 + 1 + 4 + 2);
        z->code = v;
        uint16_t top = z->stack_n, c = v;
        if (c >= z->next_code) {                /* not defined yet: prev's string + its first byte */
            spend(4);
            t->stack[top++] = (uint8_t)z->first;
            c = z->prev;
        }
        v = lzw_string(t, c, &top);
        z->first = v;
        z->stack_n = top;
        if (z->next_code > LZW_LAST_CODE) {     /* the table is full */
            lzw_flags.cf = 0; lzw_flags.zf = 0;
        } else {
            spend(7);
            lzw_flags.cf = z->next_code < LZW_LAST_CODE;
            t->suffix[z->next_code] = (uint8_t)z->first;
            t->prefix[z->next_code] = z->prev;
            z->next_code++;
            lzw_flags.zf = z->next_code == 0;
        }
        z->prev = z->code;
    }
    return v;
}

#if GAME_LIFT
// @lift B285 near timed plain=lzw_byte
/* ax = the next unpacked byte (bx, cx, dx, si, ds kept) */
void lzw_next_byte(void)
{
    ax = lzw_byte();
    set_cf(lzw_flags.cf); set_zf(lzw_flags.zf);
}
#endif /* GAME_LIFT */

/* the next two unpacked bytes, low first */
uint16_t lzw_word(void)
{
    spend(9);
    uint8_t lo = (uint8_t)lzw_byte();
    uint8_t hi = (uint8_t)lzw_byte();
    return (uint16_t)(hi << 8 | lo);
}

#if GAME_LIFT
// @lift B32D near timed plain=lzw_word
/* ax = the next two unpacked bytes, low first (bx kept) */
void lzw_next_word(void)
{
    ax = lzw_word();
    set_cf(lzw_flags.cf); set_zf(lzw_flags.zf);
}
#endif /* GAME_LIFT */

/* unpack n bytes (0: 64K) to seg:off; returns the last as lzw_byte gave it */
uint16_t lzw_unpack_to(uint16_t seg, uint16_t off, uint16_t n)
{
    uint16_t v;
    spend(1);
    do {
        spend(4);
        v = lzw_byte();
        SET8(seg, off++, (uint8_t)v);
    } while (--n);
    return v;
}

#if GAME_LIFT
// @lift B33C near timed plain=lzw_unpack_to
/* unpack dx bytes to es:di: di moves on, dx = 0, ax = the last byte */
void lzw_unpack(void)
{
    uint16_t n = dx;
    ax = lzw_unpack_to(es, di, n);
    di += n;
    dx = 0;
    set_cf(lzw_flags.cf); set_zf(1);
}

/* the registers lzw_unpack leaves after unpacking to seg up to end, last its last byte: for the
   driver call after it */
static void unpacked_regs(uint16_t seg, uint16_t end, uint16_t last)
{
    es = seg;
    di = end;
    dx = 0;
    ax = last;
    set_cf(lzw_flags.cf); set_zf(1);
}
#endif /* GAME_LIFT */

/* ---- pictures ---- */

#define PICTURE_ROWS        200
#define PICTURE_ROW_BYTES   0x140

/* load a full-screen picture from the level file file_name, row by row through the driver, and
   put the camera and the sprite queues back to the start */
void picture_from_file(void)
{
    CHARGED(level_file_read, level_file_load());
    sprite_image_at = 0;
    lzw_start();
    for (uint16_t rows = PICTURE_ROWS; rows; rows--) {
        uint16_t last = lzw_unpack_to(game_dseg, line_buf, PICTURE_ROW_BYTES);
#if GAME_LIFT
        unpacked_regs(game_dseg, line_buf + PICTURE_ROW_BYTES, last);
        cx = rows;
        call_asm(drv_entry(DRV_PUT_ROW));
#else
        (void)last;
        DRV(DRV_PUT_ROW, put_row());
#endif
    }
    next_cam_x = next_cam_xfine = next_cam_y = next_cam_yfine = 0;
    cam_x = cam_xfine = cam_y = cam_yfine = 0;
    spr_top_used = 0;
    spr_back_end = SPR_BACK;
    spr_front_end = SPR_FRONT;
}

#if GAME_LIFT
// @lift B344 near plain=picture_from_file
/* ax = cx = 0, zf set (the rest as the driver leaves them) */
void picture_load(void)
{
    picture_from_file();
    ax = 0;
    cx = 0;
    flags_logic(0);
}
#endif /* GAME_LIFT */

/* ---- sprites ---- */

/* load the sprite images of a file into sprite_image_seg, from sprite_image_at on, and fill the
   frames from offset frames on, one for each (the box and the image's place from the file, its
   width, where its image is). Returns the offset after the last frame */
uint16_t sprites_from_file(uint16_t frames)
{
    uint16_t seg = sprite_image_seg;
    CHARGED(level_file_read, level_file_load());
    uint16_t count;
    CHARGED(file_word, count = file_next_word());
    lzw_start();
    uint16_t at = frames;
    do {
        uint16_t head = sprite_image_at;
        if (head >= sprite_image_end) { level_file_fatal(FILE_ERR_FULL); return at; }
        sprite_image_at += sizeof(Mm3ImageHead);
        Mm3FrameLoad *f = (Mm3FrameLoad *)VPTR(at);
        f->image_off = head;
        f->image_seg = seg;
        for (int k = 0; k < 4; k++) f->box[k] = lzw_word();
        f->off_x = lzw_word();
        f->off_y = lzw_word();
        uint16_t size = lzw_word();             /* width (bytes), height */
        Mm3ImageHead *h = (Mm3ImageHead *)&cpu.memory[LIN(seg, head)];
        h->width = (uint8_t)size;
        h->height = (uint8_t)(size >> 8);
        f->width = (uint16_t)(h->width << 3);
        sprite_width_bytes = h->width;
        sprite_height = h->height;
        uint16_t area = (uint16_t)(h->width * h->height);
        sprite_area = area;
        h->size = (uint16_t)(5 * area);         /* four planes and a mask */
        h->zero = 0;
        uint16_t packed = (uint16_t)(IMAGE_PACKED_PER_BYTE * area), from = sprite_image_at;
        uint16_t last = lzw_unpack_to(seg, from, packed);
#if GAME_LIFT
        unpacked_regs(seg, (uint16_t)(from + packed), last);
        bl = h->height;
        cx = count;
        si = at;
        call_asm(drv_entry(DRV_CONVERT_SPRITES));
#else
        (void)last;
        DRV(DRV_CONVERT_SPRITES, convert_sprites(seg));
#endif
        at += FRAME_SIZE;
    } while (--count);
    return at;
}

#if GAME_LIFT
// @lift B391 near plain=sprites_from_file
/* si = the frames: si past them, bx kept, cx = 0, flags of the last add */
void sprites_load(void)
{
    uint16_t sbx = bx;
    si = sprites_from_file(si);
    set_cf(si < FRAME_SIZE); set_zf(si == 0);
    bx = sbx;
    cx = 0;
}
#endif /* GAME_LIFT */

/* ---- what the map makes ---- */

/* the tile at map index cell (the offset into the map's segment wraps at 64K) */
static uint8_t map_cell_at(uint16_t cell)
{
    return M8(map_seg(), (uint16_t)(offsetof(Mm3Map, cell) + cell));
}

/* add an object for every map cell of each tile kind that makes objects (KIND_MAKES_OBJECT; its
   type comes from the file), up to MAP_OBJECTS_MAX objects. Kinds with KIND_HAS_CELL make
   objects that remember their cell */
Mm3KindScan objects_from_kinds(void)
{
    Mm3Map *m = mm3_map();
    Mm3KindScan r = { 0, 0, 0, 0, 0, 0 };
    for (uint16_t kind = 0; kind < 0x100; kind++) {
        if (!(m->breaks[kind] & KIND_MAKES_OBJECT)) continue;
        r.kinds++;
        V16(line_buf) = map_handler(lzw_word());
        r.value = V16(line_buf);
        r.last_placed = 0;
        uint16_t n = map_cells, cell = 0;
        do {
            if (map_cell_at(cell) == kind && object_count < MAP_OBJECTS_MAX) {
                Mm3Obj *o = stage_obj(object_count);
                object_count++;
                o->handler = V16(line_buf);
                o->flags = OBJ_PRESENT;
                o->home_x = (uint16_t)(((cell % map_w) << 4) + 8);
                o->home_y = (uint16_t)((cell / map_w + 1) << 4);
                if (m->breaks[kind] & KIND_HAS_CELL) {
                    o->flags |= OBJ_TOUCHED;
                    o->home_cell = cell;
                    o->home_tile = (uint8_t)kind;
                }
                r.placed = r.last_placed = 1;
                r.home_x = o->home_x;
                r.home_y = o->home_y;
            }
            cell++;
        } while (--n);
    }
    return r;
}

#if GAME_LIFT
/* the registers objects_from_map leaves */
static void objects_regs(const Mm3KindScan *r)
{
    es = map_seg();
    bx = 0x100;
    if (!r->kinds) {                            /* from the mul at the start */
        uint32_t p = (uint32_t)OBJ_SIZE * object_count;
        ax = (uint16_t)p;
        dx = (uint16_t)(p >> 16);
    } else {
        ax = r->last_placed ? r->home_y : r->value;
        dx = r->placed ? r->home_x : 0;
        cx = 0;
        si = map_cells;
    }
    di = (uint16_t)(OBJ_LIST + OBJ_SIZE * object_count);
    set_cf(0); set_zf(1);
}

// @lift B42B near plain=objects_from_kinds
void objects_from_map(void)
{
    Mm3KindScan r = objects_from_kinds();
    objects_regs(&r);
}
#endif /* GAME_LIFT */

/* list the map cells of the breakable tile kinds (KIND_HAS_CELL; the hits they take come from
   the file), up to BREAKABLES_MAX */
Mm3KindScan breakables_from_map(void)
{
    Mm3Map *m = mm3_map();
    Mm3KindScan r = { 0, 0, 0, 0, 0, 0 };
    breakables_n = 0;
    for (uint16_t kind = 0; kind < 0x100; kind++) {
        if (!(m->breaks[kind] & KIND_HAS_CELL)) continue;
        r.kinds++;
        r.value = lzw_byte();
        uint16_t n = map_cells, cell = 0;
        do {
            if (map_cell_at(cell) == kind && breakables_n < BREAKABLES_MAX) {
                Mm3Breakable *b = breakable_at(breakables_n);
                breakables_n++;
                b->cell = cell;
                b->hits = (int8_t)r.value;
            }
            cell++;
        } while (--n);
    }
    return r;
}

#if GAME_LIFT
/* the registers tile_anims_from_map leaves */
static void breakables_regs(const Mm3KindScan *r)
{
    es = map_seg();
    bx = 0x100;
    di = (uint16_t)(BREAKABLES + 3 * breakables_n);
    if (r->kinds) {
        ax = r->value;
        cx = 0;
        si = map_cells;
    }
    set_cf(0); set_zf(1);
}

// @lift B4B8 near plain=breakables_from_map
/* (the breakable blocks, see breakables_from_map) */
void tile_anims_from_map(void)
{
    Mm3KindScan r = breakables_from_map();
    breakables_regs(&r);
}
#endif /* GAME_LIFT */

/* the level file's extension: file_name with "?.ext" */
static void file_extension(const char *ext)
{
    for (int i = 0; i < 3; i++) V8((uint16_t)(file_ext + 1 + i)) = (uint8_t)ext[i];
}

#define TILES           0x100
#define TILE_BYTES      0x100
#define TILE_MASK_BYTES 0x20

/* one tile's image or mask, unpacked to line_buf, to the driver's routine for operation op
   (DRV_STORE_TILE, DRV_STORE_TILE_MASK); at: the driver's place for it (di), which it moves on
   and is returned. n = tiles left */
static uint16_t tile_to_driver(int op, uint16_t bytes, uint16_t at, uint16_t n)
{
    uint16_t last = lzw_unpack_to(game_dseg, line_buf, bytes);
#if GAME_LIFT
    unpacked_regs(game_dseg, (uint16_t)(line_buf + bytes), last);
    di = at;
    cx = n;
    call_asm(drv_entry(op));
    return di;
#else
    (void)last; (void)n;
    uint16_t next;
    if (op == DRV_STORE_TILE) DRV_GET(DRV_STORE_TILE, at, next, store_tile(at));
    else DRV_GET(DRV_STORE_TILE_MASK, at, next, store_tile_mask(at));
    return next;
#endif
}

/* load the level's tiles ("?.ZBL"): 256 images and 256 masks through the driver, the tile
   kinds' tables (Mm3Map), then the breakable cells and the map's objects */
Mm3TileScan tiles_from_file(void)
{
    Mm3TileScan s;
    file_extension("ZBL");
    CHARGED(level_file_read, level_file_load());
    lzw_start();
    uint16_t at = 0;
    for (uint16_t n = TILES; n; n--) at = tile_to_driver(DRV_STORE_TILE, TILE_BYTES, at, n);
    at = 0;
    for (uint16_t n = TILES; n; n--) at = tile_to_driver(DRV_STORE_TILE_MASK, TILE_MASK_BYTES, at, n);
    lzw_unpack_to(map_seg(), 0, offsetof(Mm3Map, cell));
    s.breakables = breakables_from_map();
    s.objects = objects_from_kinds();
    return s;
}

#if GAME_LIFT
// @lift B4FC near plain=tiles_from_file
/* the registers objects_from_map leaves */
void tiles_load(void)
{
    Mm3TileScan s = tiles_from_file();
    cx = 0;
    breakables_regs(&s.breakables);
    objects_regs(&s.objects);
}
#endif /* GAME_LIFT */

/* clear the object */
void obj_zero(Mm3Obj *o)
{
    memset(o, 0, sizeof *o);
}

#if GAME_LIFT
// @lift B55D near plain=obj_zero
/* clear the object at di (cx, di kept) */
void obj_clear(void)
{
    obj_zero(obj_at(di));
    set_zf((uint16_t)(di + OBJ_SIZE) == 0);
}
#endif /* GAME_LIFT */

/* the level's placed objects: PLACED_FIRST empty slots first (the boss and its shots), then
   for each object its handler, facing, home and area (tiles), and the empty slots after it for
   its own shots */
Mm3Placed placed_from_file(void)
{
    Mm3Placed r = { NULL, 0 };
    object_count = PLACED_FIRST;
    for (int i = 0; i < PLACED_FIRST; i++) obj_zero(stage_obj(i));
    uint16_t n = lzw_word();
    if (n == 0) return r;
    do {
        Mm3Obj *o = stage_obj(object_count);
        obj_zero(o);
        uint16_t type = lzw_word();
        o->handler = placed_handler(type);
        uint16_t slots = placed_slots(type);
        o->facing = (uint8_t)lzw_byte();
        lzw_byte();                             /* not used */
        o->home_x = (uint16_t)((lzw_word() << 4) + 8);
        o->home_y = (uint16_t)((lzw_word() + 1) << 4);
        o->area_left = (uint16_t)(lzw_word() << 4);
        o->area_right = (uint16_t)((lzw_word() << 4) + 15);
        o->area_top = (uint16_t)(lzw_word() << 4);
        o->area_bottom = (uint16_t)((lzw_word() << 4) + 15);
        o->flags = OBJ_PRESENT;
        object_count++;
        for (slots--; slots; slots--) {         /* (0 slots: 64K) */
            obj_zero(stage_obj(object_count));
            object_count++;
        }
        r.last = o;
        r.type = type;
    } while (--n);
    return r;
}

#if GAME_LIFT
/* the registers objects_load leaves (bx: twice the last type, if there was an object) */
static void placed_regs(Mm3Placed r)
{
    cx = 0;
    dx = 0;
    di = (uint16_t)(OBJ_LIST + OBJ_SIZE * object_count);
    if (!r.last) { ax = 0; flags_logic(0); return; }
    ax = r.last->area_bottom;
    bx = (uint16_t)(r.type << 1);
    set_cf(di < OBJ_SIZE); set_zf(1);
}

// @lift B56B near plain=placed_from_file
void objects_load(void)
{
    placed_regs(placed_from_file());
}
#endif /* GAME_LIFT */

#define MAP_ROWS        0xE0                    /* rows in the row table */
#define SCREEN_TILES_W  20
#define SCREEN_TILES_H  13

/* load the level's map ("?.ZSC"): its size, the cells, the row table, where the player starts,
   then the placed objects */
Mm3Placed map_from_file(void)
{
    file_extension("ZSC");
    CHARGED(level_file_read, level_file_load());
    CHARGED(file_word, map_w = file_next_word());
    CHARGED(file_word, map_h = file_next_word());
    map_cells = (uint16_t)(map_h * map_w);
    lzw_start();
    lzw_unpack_to(map_seg(), offsetof(Mm3Map, cell), map_cells);
    map_px_w_limit = (uint16_t)((map_w - SCREEN_TILES_W) << 4);
    map_px_h_limit = (uint16_t)((map_h - SCREEN_TILES_H) << 4);
    map_screen_cells = (uint16_t)(map_w * SCREEN_TILES_H);
    uint16_t start = 0;
    for (int row = 0; row < MAP_ROWS; row++) {
        map_row_start(row) = start;
        start += map_w;
    }
    start_tx = restart_col = lzw_word();
    start_ty = restart_row = lzw_word();
    restart_cell = 0;
    return placed_from_file();
}

#if GAME_LIFT
// @lift B625 near plain=map_from_file
/* the registers objects_load leaves (es = the map, bx = 1C0h if no object) */
void map_load(void)
{
    Mm3Placed r = map_from_file();
    es = map_seg();
    bx = 2 * MAP_ROWS;
    placed_regs(r);
}
#endif /* GAME_LIFT */
