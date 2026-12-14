package io.github.mmdosduo;

import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/* The game data: copies each game's files from a folder the player picked (Storage Access
 * Framework) to the app's files/mm1 and files/mm3, and a "music" folder to files/music.
 * The scan is breadth first; each game is the first folder holding its EXE. Each file is checked
 * against the size the provider reports, and a folder is copied beside the old one before
 * replacing it, so a failed copy keeps the old one. Music file names keep their case, since the
 * [music] mapping names them. */
final class GameData {
    private static final String TAG = "mmdos-duo";
    /* how deep below the picked folder the scan goes, and how many entries at most */
    private static final int MAX_DEPTH = 6, MAX_ENTRIES = 30000;

    /* id (the folder in the app's files, and main.c's name for the game), title, EXE, then the
     * extensions of its data files (any letter case) */
    static final String[][] GAMES = {
        { "mm1", "Mega Man", "MM.EXE", ".FRM", ".BLK", ".BIN", ".SCN", ".STA" },
        { "mm3", "Mega Man 3", "MM3.EXE", ".VFR", ".ZBL", ".ZSC", ".STA" },
    };
    /* each game's EXE size, to know it under another name (some copies of Mega Man 3 have
     * MM.EXE); engine/engine.c find_exe does the same */
    private static final long[] EXE_SIZE = { 20349, 36114 };
    private static final String[] EXE_NAMES = { "MM.EXE", "MM3.EXE", "MM1.EXE", "MEGAMAN.EXE", "MEGAMAN3.EXE" };

    /* d is game gi's EXE: its own name unless the size is another game's, or a known name with
     * the game's size */
    private static boolean isExe(Doc d, int gi) {
        if (d.dir) return false;
        String up = d.name.toUpperCase(Locale.ROOT);
        if (up.equals(GAMES[gi][2])) {
            for (int k = 0; k < EXE_SIZE.length; k++) if (k != gi && d.size == EXE_SIZE[k]) return false;
            return true;
        }
        if (d.size != EXE_SIZE[gi]) return false;
        for (String n : EXE_NAMES) if (up.equals(n)) return true;
        return false;
    }

    /* the game's EXE is in the app's files */
    static boolean ready(Context ctx, String[] game) {
        File exe = new File(new File(ctx.getFilesDir(), game[0]), game[2]);
        return exe.isFile() && exe.length() > 0;
    }

    static boolean anyReady(Context ctx) {
        for (String[] g : GAMES) if (ready(ctx, g)) return true;
        return false;
    }

    /* the files the app has for the game */
    static int fileCount(Context ctx, String[] game) {
        String[] names = new File(ctx.getFilesDir(), game[0]).list();
        return names == null ? 0 : names.length;
    }

    private static final class Doc {
        final String id, name; final boolean dir; final long size;
        Doc(String id, String name, boolean dir, long size) { this.id = id; this.name = name; this.dir = dir; this.size = size; }
    }

    private final Context ctx;
    private final Uri tree;
    private final byte[] buf = new byte[64 * 1024];
    private int budget = MAX_ENTRIES;

    private GameData(Context ctx, Uri tree) { this.ctx = ctx; this.tree = tree; }

    /* copy what is in the folder; returns a message for the player, or null if no game was found */
    static String copy(Context ctx, Uri tree) throws Exception {
        return new GameData(ctx, tree).copyAll();
    }

    private List<Doc> list(String parentId) {
        List<Doc> out = new ArrayList<Doc>();
        Uri kids = DocumentsContract.buildChildDocumentsUriUsingTree(tree, parentId);
        String[] cols = { DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                          DocumentsContract.Document.COLUMN_MIME_TYPE, DocumentsContract.Document.COLUMN_SIZE };
        Cursor c = ctx.getContentResolver().query(kids, cols, null, null, null);
        if (c == null) return out;
        try {
            while (c.moveToNext() && budget > 0) {
                budget--;
                String name = c.getString(1);
                if (name == null) continue;
                out.add(new Doc(c.getString(0), name, DocumentsContract.Document.MIME_TYPE_DIR.equals(c.getString(2)),
                                c.isNull(3) ? -1 : c.getLong(3)));
            }
        } finally {
            c.close();
        }
        return out;
    }

    /* breadth first: the files of the first folder holding game gi's EXE (gi >= 0), or of the
     * first folder named dir; null if none */
    private List<Doc> find(String rootId, int gi, String dir) {
        List<String> level = new ArrayList<String>();
        level.add(rootId);
        for (int depth = 0; depth <= MAX_DEPTH && !level.isEmpty() && budget > 0; depth++) {
            List<String> next = new ArrayList<String>();
            for (String id : level) {
                List<Doc> docs = list(id);
                for (Doc d : docs) {
                    if (gi >= 0 && isExe(d, gi)) return docs;
                    if (dir != null && d.dir && d.name.equalsIgnoreCase(dir)) return list(d.id);
                }
                for (Doc d : docs) if (d.dir && !d.name.startsWith(".")) next.add(d.id);
            }
            level = next;
        }
        return null;
    }

    private String copyAll() throws Exception {
        String rootId = DocumentsContract.getTreeDocumentId(tree);
        StringBuilder msg = new StringBuilder();
        for (int gi = 0; gi < GAMES.length; gi++) {
            String[] g = GAMES[gi];
            budget = MAX_ENTRIES;
            List<Doc> docs = find(rootId, gi, null);
            if (docs == null) continue;
            File dst = new File(ctx.getFilesDir(), g[0]), tmp = new File(ctx.getFilesDir(), g[0] + ".new");
            deleteTree(tmp);
            if (!tmp.mkdirs()) throw new IOException("cannot make " + tmp);
            int n = 0;
            for (Doc d : docs) {
                if (d.dir) continue;
                String up = d.name.toUpperCase(Locale.ROOT);
                if (isExe(d, gi)) up = g[2];            /* copied under the game's own name */
                else {
                    boolean want = false;
                    for (int k = 3; k < g.length && !want; k++) want = up.endsWith(g[k]);
                    if (!want) continue;
                }
                copyDoc(d, new File(tmp, up));
                n++;
            }
            deleteTree(dst);
            if (!tmp.renameTo(dst)) throw new IOException("cannot rename " + tmp);
            if (msg.length() > 0) msg.append(", ");
            msg.append(g[1]).append(" (").append(n).append(" files)");
        }
        if (msg.length() == 0) return null;
        budget = MAX_ENTRIES;
        int tracks = copyMusic(rootId);
        if (tracks >= 0) msg.append(", music (").append(tracks).append(" tracks)");
        return "Copied " + msg + ".";
    }

    /* the tracks, and music.ini (their mapping, since the app's mmdos-duo.ini can't be edited) */
    private static final String[] MUSIC_TYPES = { ".OGG", ".OGA", ".MP3", ".FLAC", ".WAV", ".INI" };

    /* copy the music folder to files/music; returns the count, -1 if there is none */
    private int copyMusic(String rootId) throws Exception {
        List<Doc> docs = find(rootId, -1, "music");
        if (docs == null) return -1;
        File dst = new File(ctx.getFilesDir(), "music"), tmp = new File(ctx.getFilesDir(), "music.new");
        deleteTree(tmp);
        if (!tmp.mkdirs()) throw new IOException("cannot make " + tmp);
        int n = 0;
        for (Doc d : docs) {
            if (d.dir || d.name.contains("/")) continue;
            String up = d.name.toUpperCase(Locale.ROOT);
            boolean want = false;
            for (String t : MUSIC_TYPES) want |= up.endsWith(t);
            if (!want) continue;
            copyDoc(d, new File(tmp, d.name));
            n++;
        }
        deleteTree(dst);
        if (!tmp.renameTo(dst)) throw new IOException("cannot rename " + tmp);
        return n;
    }

    private void copyDoc(Doc d, File to) throws IOException {
        InputStream in = ctx.getContentResolver().openInputStream(DocumentsContract.buildDocumentUriUsingTree(tree, d.id));
        if (in == null) throw new IOException("cannot read " + d.name);
        OutputStream out = null;
        long total = 0;
        try {
            out = new FileOutputStream(to);
            for (int r; (r = in.read(buf)) > 0; total += r) out.write(buf, 0, r);
        } finally {
            in.close();
            if (out != null) out.close();
        }
        if (d.size >= 0 && total != d.size) {
            Log.w(TAG, d.name + ": " + total + " of " + d.size + " bytes");
            throw new IOException(d.name + " was not read whole (" + total + " of " + d.size + " bytes)");
        }
    }

    private static void deleteTree(File f) {
        File[] kids = f.listFiles();
        if (kids != null) for (File k : kids) deleteTree(k);
        f.delete();
    }
}
