/* asset_load.c - Mega Man: reading pictures (.STA) and sprite files (.FRM), run-length packed. */
#include "vdrv.h"

/* read n bytes of the open file to es:dx (n in cx; DOS sets cf on error) */
static void dos_read(uint16_t n, uint16_t to)
{
    bx = file_handle; cx = n;
    ds = es; dx = to;
    ax = 0x3F00; dos_int(0x21);
}

// @lift 1898 near timed
/* unpack ax bytes from the file to es:si. Packing: a count byte c, then c+1 bytes as they are
   if c < 80h, else one byte to repeat 101h-c times. Returns cf on a read error, si past the end,
   ax = the end, ds = es. (The time: the original's instructions, 26 a copied run, 30 and 3 a
   byte a repeated one) */
void read_packed(void)
{
    uint16_t end = ax + si;
    spend(1 + 3);
    do {
        dos_read(1, si);
        if (get_cf()) goto fail;
        cx = M8(es, si);
        if (!(cl & 0x80)) {
            spend(26);
            uint16_t at = si;
            si += cx + 1;
            dos_read(cx + 1, at);
            if (get_cf()) goto fail;
        } else {
            uint16_t count = cx;
            dos_read(1, si);
            cx = count;
            if (get_cf()) goto fail;
            cl ^= 0xFF; cx++;
            spend(30 + 3 * cx);
            al = M8(es, si); si++;
            for (; cx; cx--) { SET8(es, si, al); si++; }
        }
        ax = end;
    } while (si < ax);
    flags_sub16(si, ax);
    set_cf(0);
    return;
fail:
    ax = end;
    set_cf(1);
}

static void close_file(void)
{
    bx = file_handle;
    ax = 0x3E00; dos_int(0x21);
}

// @lift 3107 near
/* load a picture (192 rows) from the file named at ds:dx onto the screen, a row at a time
   through the driver. Returns cf on error, with load_error set. The file's handle is not kept:
   the reads and the close use the last file's (DOS gives the same one back). */
void load_picture(void)
{
    file_name_seg = ds; file_name_off = dx;
    ax = 0x3D00; dos_int(0x21);
    if (get_cf()) { load_error = 'O'; return; }
    load_ptr = 0;
    for (di = 0xC0; di; di--) {
        es = game_dseg; si = file_buf;
        ax = 0xA0;
        read_packed();
        if (get_cf()) {
            load_error = 'R';
            close_file(); set_cf(1);
            return;
        }
        call_asm(V16(drv_load_row));
    }
    set_zf(1);
    close_file();
    set_cf(0);
}

// @lift 3165 near
/* load a sprite file named at ds:dx to segment ax (cx bytes free there), filling in the
   descriptors at es:di (18 bytes each, from +0Ch: x extent, data offset and segment).
   The file starts with the number of sprites; each has its cols and rows, then packed data
   (5 bytes per 8 pixels: mask and 4 planes) that the driver converts. Returns cf on error. */
void load_sprites(void)
{
    file_name_seg = ds; file_name_off = dx;
    load_seg = ax; load_limit = cx;
    load_ptr = 0;
    ax = 0x3D00; dos_int(0x21);
    if (get_cf()) { load_error = 'O'; return; }
    file_handle = ax;
    bx = ax; cx = 2;
    ds = game_dseg; dx = file_buf;
    ax = 0x3F00; dos_int(0x21);
    if (get_cf()) { load_error = 'R'; goto fail; }
    flags_add16(di, 0x0C);
    di += 0x0C;
    si = V16(file_buf);                         /* number of sprites */
    ds = load_seg;
    do {
        bx = file_handle; cx = 2; dx = load_ptr;
        ax = 0x3F00; dos_int(0x21);              /* cols, rows */
        if (get_cf()) { load_error = 'R'; goto fail; }
        bx = load_ptr;
        load_ptr += 5;                           /* header: cols, rows, size, mirrored flag */
        SET16(es, di + 2, bx);
        SET16(es, di + 4, ds);
        uint8_t cols = DS8(bx), rows = DS8(bx + 1);
        ax = (uint8_t)(cols << 3);
        SET16(es, di, ax);
        load_cols = cols;
        load_rows = rows;
        cx = cols * rows;
        ax = cx * 5;
        DS16(bx + 2) = ax;
        DS8(bx + 4) = 0;
        load_units = cx;
        uint16_t ses = es, ssi = si;
        es = load_seg; si = load_ptr;
        read_packed();
        es = ses; si = ssi;
        if (get_cf()) { load_error = 'R'; goto fail; }
        call_asm(V16(drv_prep_sprite));
        flags_add16(di, 0x12);                   /* a failed read keeps these flags but cf */
        di += 0x12;
        si--;
        set_zf(si == 0);
    } while (si);
    load_error = 'V';
    bx = load_ptr;
    flags_sub16(bx, load_limit);
    if (bx >= load_limit) goto fail;
    close_file();
    set_cf(0);
    return;
fail:
    close_file();
    set_cf(1);
}
