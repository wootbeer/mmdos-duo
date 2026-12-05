/* level_files.c - Mega Man 3: unpacking the level files (B13B-B6B6): the file buffer, LZW
 * (12-bit codes), and loading pictures, sprites, tiles, the map and the objects.
 *
 * A level file is read whole into file_buf_seg (level_file_read). The byte readers here
 * go to the fatal-error screen when the file is too short; other routines call them
 * through call_asm (FILE_BYTE, ...) because that path never comes back. */
#include "level_objects.h"

/* the file is shorter than its contents say */
static void file_too_short(void)
{
    file_error = 4;
    jmp_far(game_dseg, FILE_FATAL);
}

// @lift B13B near timed
/* al = next byte of the file, ah = 0 */
void file_byte(void)
{
    if (file_left < 1) { spend(4); file_too_short(); return; }
    spend(13);
    ax = M8(file_buf_seg, file_pos);
    file_pos++;
    file_left--;
    set_zf(file_left == 0); set_cf(0);
}

// @lift B168 near timed
/* ax = next word of the file */
void file_word(void)
{
    if (file_left < 2) { spend(4); file_too_short(); return; }
    spend(12);
    ax = M16(file_buf_seg, file_pos);
    file_left -= 2;
    set_zf(file_left == 0); set_cf(0);
    file_pos += 2;
}

// @lift B194 near
/* not reached by the tests (only rle_unpack uses it) */
/* copy the next ax bytes of the file to es:di (di moves on) */
void file_copy(void)
{
    if (file_left < ax) { file_too_short(); return; }
    for (uint16_t i = 0; i < ax; i++) SET8(es, di++, M8(file_buf_seg, file_pos + i));
    file_left -= ax;
    set_zf(file_left == 0); set_cf(0);
    file_pos += ax;
}

// @lift B1C3 near
/* not reached by the tests: nothing in the game calls it */
/* unpack dx bytes of run-length code to es:di: n < 80h copies n+1 bytes, else the next byte
   repeats 101h-n times */
void rle_unpack(void)
{
    uint16_t scx = cx;
    dx += di;
    do {
        call_asm(FILE_BYTE);
        if (!(al & 0x80)) {
            ax++;
            call_asm(FILE_COPY);
        } else {
            al = -al;
            ax++;
            cx = ax;
            call_asm(FILE_BYTE);
            for (; cx; cx--) SET8(es, di++, al);
        }
    } while (di < dx);
    flags_cmp(di, dx);
    cx = scx;
}

// @lift B1F3 near timed
/* push the string of LZW code ax onto the stack at ds:si (last byte first), down to its
   first byte, which is left in ax. (The time: the original's instructions, 9 a byte and 3) */
void lzw_unwind(void)
{
    spend(3);
    while (ax > 0xFF) {
        spend(9);
        bx = ax;
        SET8(ds, si, M8(ds, bx + lzw_suffix));
        si++;
        bx <<= 1;
        ax = M16(ds, bx + lzw_prefix);
    }
    flags_cmp(ax, 0xFF);
}

// @lift B20A near timed
/* ax = the next 12-bit code; the bits come from the top of a 32-bit buffer (cx = dx = 0) */
void lzw_read_code(void)
{
    while (lzw_bits <= 0x18) {
        spend(11 + 3 * (0x18 - lzw_bits));    /* the original's instructions: a shift a bit */
        call_asm(FILE_BYTE);
        uint32_t v = (uint32_t)ax << (0x18 - lzw_bits);
        lzw_buf_hi |= v >> 16;
        lzw_buf_lo |= (uint16_t)v;
        lzw_bits += 8;
    }
    spend(104);
    uint32_t buf = (uint32_t)lzw_buf_hi << 16 | lzw_buf_lo;
    ax = buf >> 20;
    dx = 0;
    cx = 0;
    buf <<= 12;
    lzw_buf_hi = buf >> 16;
    lzw_buf_lo = (uint16_t)buf;
    set_cf(lzw_bits < 12);
    lzw_bits -= 12;
    set_zf(lzw_bits == 0);
}

// @lift B261 near
/* start unpacking */
void lzw_reset(void)
{
    lzw_bits = 0;
    lzw_buf_lo = 0;
    lzw_buf_hi = 0;
    lzw_next_code = 0x100;
    lzw_stack_n = 0xFFFF;
}

// @lift B285 near timed
/* ax = the next unpacked byte. The strings are built in lzw_out_seg: the stack of bytes
   still to come from offset 0, the code table at lzw_suffix and lzw_prefix. (The time: the
   original's instructions on each path) */
void lzw_next_byte(void)
{
    uint16_t sds = ds, sbx = bx, scx = cx, sdx = dx, ssi = si;
    ds = lzw_out_seg;
    spend(8 + 6);                               /* in and out */
    if (lzw_stack_n == 0xFFFF) {                /* the first code is a byte */
        spend(5);
        lzw_stack_n = 0;
        lzw_read_code();
        lzw_prev = ax;
        lzw_first = ax;
    } else if (lzw_stack_n != 0) {              /* more of the last string */
        spend(7);
        lzw_stack_n--;
        set_zf(lzw_stack_n == 0); set_cf(0);
        ax = M8(ds, lzw_stack_n);
    } else {
        spend(5);
        lzw_read_code();
        if (ax == 0xFFF) {                      /* the end */
            flags_cmp(ax, 0xFFF);
        } else {
            spend(5 + 1 + 4 + 2);
            lzw_code = ax;
            si = lzw_stack_n;
            if (ax >= lzw_next_code) {          /* not defined yet: prev's string + its first byte */
                spend(4);
                SET8(ds, si, (uint8_t)lzw_first);
                si++;
                ax = lzw_prev;
            }
            lzw_unwind();
            lzw_first = ax;
            lzw_stack_n = si;
            if (lzw_next_code > 0xFFE) {        /* the table is full */
                set_cf(0); set_zf(0);
            } else {
                spend(7);
                int below = lzw_next_code < 0xFFE;
                si = lzw_next_code;
                SET8(ds, si + lzw_suffix, (uint8_t)lzw_first);
                si <<= 1;
                SET16(ds, si + lzw_prefix, lzw_prev);
                lzw_next_code++;
                set_zf(lzw_next_code == 0); set_cf(below);
            }
            lzw_prev = lzw_code;
        }
    }
    si = ssi; dx = sdx; cx = scx; bx = sbx; ds = sds;
}

// @lift B32D near timed
/* ax = the next two unpacked bytes, low first */
void lzw_next_word(void)
{
    uint16_t sbx = bx;
    spend(9);
    lzw_next_byte();
    uint8_t lo = al;
    lzw_next_byte();
    ah = al;
    al = lo;
    bx = sbx;
}

// @lift B33C near timed
/* unpack dx bytes to es:di */
void lzw_unpack(void)
{
    spend(1);
    do {
        spend(4);
        lzw_next_byte();
        SET8(es, di++, al);
    } while (--dx);
    set_zf(1);
}

// @lift B344 near
/* load a full-screen picture (200 rows of 140h bytes, through the driver) from the open
   level file name, and put the camera and the sprite queues back to the start */
void picture_load(void)
{
    call_asm(FILE_READ);
    V16(0x55C8) = 0;                            /* sprite image space used */
    lzw_reset();
    cx = 200;
    do {
        es = game_dseg;
        di = line_buf;
        dx = 0x140;
        lzw_unpack();
        call_asm(drv_picture_row);
    } while (--cx);
    ax = 0;
    next_cam_x = next_cam_xfine = next_cam_y = next_cam_yfine = 0;
    cam_x = cam_xfine = cam_y = cam_yfine = 0;
    spr_top_used = 0;
    spr_back_end = SPR_BACK;
    spr_front_end = SPR_FRONT;
    flags_logic(0);
}

// @lift B391 near
/* load the sprite images of a file into es = V16(55C4h), from V16(55C8h) on, and fill the
   table of 12h-byte records at si (six words, the size, the image's far pointer) */
void sprites_load(void)
{
    uint16_t sbx = bx;
    es = V16(0x55C4);
    call_asm(FILE_READ);
    call_asm(FILE_WORD);
    cx = ax;
    lzw_reset();
    do {
        di = V16(0x55C8);
        if (di >= V16(0x55C6)) {                /* no room */
            bx = sbx;
            file_error = 5;
            jmp_far(game_dseg, FILE_FATAL);
            return;
        }
        V16(0x55C8) += 5;
        V16(si + 0x0E) = di;
        V16(si + 0x10) = es;
        for (int k = 0; k < 6; k++) {
            lzw_next_word();
            V16(si + 2 * k) = ax;
        }
        lzw_next_word();                        /* width (bytes), height */
        SET16(es, di, ax);
        ax = (ax & 0xFF) << 3;
        V16(si + 0x0C) = ax;                    /* width in pixels */
        al = M8(es, di);
        V8(0x55CC) = al;
        bl = M8(es, di + 1);
        V8(0x55CA) = bl;
        ax = al * bl;
        V16(0x55CE) = ax;
        dx = ax * 5;                            /* four planes and a mask */
        SET16(es, di + 2, dx);
        SET8(es, di + 4, 0);
        ax <<= 2;
        dx += ax;                               /* bytes to unpack: 9 per pixel byte */
        di = V16(0x55C8);
        lzw_unpack();
        call_asm(drv_sprite_image);
        set_cf(si > 0xFFFF - 0x12);
        si += 0x12;
        set_zf(si == 0);
    } while (--cx);
    bx = sbx;
}

// @lift B42B near
/* add an object for every map cell of each tile kind that makes objects (flag 40h; its
   handler number comes from the file), up to 96h objects. Tile kinds with flag 10h make
   objects that remember their cell. */
void objects_from_map(void)
{
    ax = game_dseg + MAP_SEG_PARA;
    es = ax;
    bx = 0;
    uint32_t p = (uint32_t)OBJ_SIZE * object_count;
    ax = p;
    dx = p >> 16;
    di = object_list + ax;
    for (; bx < 0x100; bx++) {
        if (!(M8(es, bx) & 0x40)) continue;
        lzw_next_word();
        si = ax << 1;
        V16(line_buf) = V16(si + 0x195A);       /* the handler */
        cx = map_cells;
        si = 0;
        do {
            if (bl == M8(es, si + 0x400) && object_count < 0x96) {
                object_count++;
                OB16(di, O_HANDLER) = V16(line_buf);
                OB8(di, O_FLAGS) = OF_PRESENT;
                ax = si / map_w;
                dx = si % map_w;
                dx = (dx << 4) + 8;
                OB16(di, O_HOME_X) = dx;
                ax = (ax + 1) << 4;
                OB16(di, O_HOME_Y) = ax;
                if (M8(es, bx) & 0x10) {
                    OB8(di, O_FLAGS) |= 0x10;
                    OB16(di, O_TILE_AT) = si;
                    OB8(di, O_TILE_ID) = bl;
                }
                di += OBJ_SIZE;
            }
            si++;
        } while (--cx);
    }
    set_zf(1); set_cf(0);
}

// @lift B4B8 near
/* list the map cells of animated tile kinds (flag 10h; the byte from the file goes with
   each), up to 32h, at 4D67h as (cell word, byte) */
void tile_anims_from_map(void)
{
    ax = game_dseg + MAP_SEG_PARA;
    es = ax;
    bx = 0;
    V16(0x4DFD) = 0;
    di = 0x4D67;
    for (; bx < 0x100; bx++) {
        if (!(M8(es, bx) & 0x10)) continue;
        lzw_next_byte();
        cx = map_cells;
        si = 0;
        do {
            if (bl == M8(es, si + 0x400) && V16(0x4DFD) < 0x32) {
                V16(0x4DFD)++;
                V16(di) = si;
                V8(di + 2) = al;
                di += 3;
            }
            si++;
        } while (--cx);
    }
    set_zf(1); set_cf(0);
}

// @lift B4FC near
/* load the level's tiles ("?.ZBL"): 256 images and 256 masks through the driver, the tile
   kind flags, then the animated cells and the map's objects */
void tiles_load(void)
{
    bx = file_ext;
    V8(bx + 1) = 'Z';
    V8(bx + 2) = 'B';
    V8(bx + 3) = 'L';
    call_asm(FILE_READ);
    lzw_reset();
    for (int pass = 0; pass < 2; pass++) {
        cx = 0x100;
        di = 0;
        do {
            uint16_t sdi = di;
            es = game_dseg;
            di = line_buf;
            dx = pass ? 0x20 : 0x100;
            lzw_unpack();
            di = sdi;
            call_asm(pass ? drv_tile_mask : drv_tile_image);
        } while (--cx);
    }
    di = game_dseg + MAP_SEG_PARA;
    es = di;
    di = 0;
    dx = 0x400;
    lzw_unpack();
    tile_anims_from_map();
    objects_from_map();
}

// @lift B55D near
/* clear the object at di (cx, di kept) */
void obj_clear(void)
{
    for (int i = 0; i < OBJ_SIZE; i++) V8(di + i) = 0;
    set_zf((uint16_t)(di + OBJ_SIZE) == 0);
}

/* on to the next object, with the flags of the add */
static void next_slot(void)
{
    set_cf(di > 0xFFFF - OBJ_SIZE);
    di += OBJ_SIZE;
    set_zf(di == 0);
    object_count++;
}

// @lift B56B near
/* the level's placed objects: eight empty slots first (the player's shots), then for each
   object its handler, facing, home and area (tiles) and the empty slots after it for its
   own shots */
void objects_load(void)
{
    cx = 8;
    object_count = cx;
    di = object_list;
    do {
        obj_clear();
        di += OBJ_SIZE;
    } while (--cx);
    lzw_next_word();
    dx = ax;
    if (dx == 0) { flags_logic(0); return; }
    do {
        obj_clear();
        lzw_next_word();
        bx = ax << 1;
        OB16(di, O_HANDLER) = V16(bx + 0x1A27);
        cx = V16(bx + 0x1A73);                  /* slots it takes */
        lzw_next_byte();
        OB8(di, O_FACING) = al;
        lzw_next_byte();
        lzw_next_word();
        ax = (ax << 4) + 8;
        OB16(di, O_HOME_X) = ax;
        lzw_next_word();
        ax = (ax + 1) << 4;
        OB16(di, O_HOME_Y) = ax;
        lzw_next_word();
        ax <<= 4;
        OB16(di, O_XMIN) = ax;
        lzw_next_word();
        ax = (ax << 4) + 15;
        OB16(di, O_XMAX) = ax;
        lzw_next_word();
        ax <<= 4;
        OB16(di, O_YMIN) = ax;
        lzw_next_word();
        ax = (ax << 4) + 15;
        OB16(di, O_YMAX) = ax;
        OB8(di, O_FLAGS) = OF_PRESENT;
        next_slot();
        for (cx--; cx; cx--) {
            obj_clear();
            next_slot();
        }
    } while (--dx);
    set_zf(1);
}

// @lift B625 near
/* load the level's map ("?.ZSC"): its size, the cells, the row table, where the player
   starts, then the objects */
void map_load(void)
{
    bx = file_ext;
    V8(bx + 1) = 'Z';
    V8(bx + 2) = 'S';
    V8(bx + 3) = 'C';
    call_asm(FILE_READ);
    call_asm(FILE_WORD);
    map_w = ax;
    call_asm(FILE_WORD);
    map_h = ax;
    uint32_t p = (uint32_t)ax * map_w;
    ax = p;
    dx = p >> 16;
    map_cells = ax;
    lzw_reset();
    dx = ax;
    di = game_dseg + MAP_SEG_PARA;
    es = di;
    di = 0x400;
    lzw_unpack();
    ax = (map_w - 0x14) << 4;
    map_px_w_limit = ax;
    ax = (map_h - 0x0D) << 4;
    map_px_h_limit = ax;
    bx = 0x0D;
    p = (uint32_t)map_w * 0x0D;
    ax = p;
    dx = p >> 16;
    map_screen_cells = ax;
    cx = 0xE0;
    ax = 0;
    bx = 0;
    do {
        V16(map_row_start + bx) = ax;
        bx += 2;
        ax += map_w;
    } while (--cx);
    lzw_next_word();
    start_tx = restart_tx = ax;
    lzw_next_word();
    start_ty = restart_ty = ax;
    ax = 0;
    V16(0x4E05) = 0;
    objects_load();
}
