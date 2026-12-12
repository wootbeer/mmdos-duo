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

/* The game data: what each game reads, where the app keeps it (its own files/mm1 and files/mm3,
 * where platform/main.c finds it) and the copy from a folder the player picked with the system's
 * folder picker (Storage Access Framework, no storage permission).
 *
 * The picked folder is scanned breadth first, up to MAX_DEPTH levels down, as descore's launcher
 * does: each game is the first folder found holding its EXE (MM.EXE, MM3.EXE). A folder named
 * "music" is copied too, to files/music: the tracks for custom music (OGG, MP3, FLAC, WAV, the
 * names kept as they are, since the [music] mapping names them) and music.ini, the mapping. Each
 * file is checked against the size the provider reports (an interrupted read can leave a short
 * file), and a game's folder is copied beside the old one and then put in its place, so a failed
 * copy leaves the old one. */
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

    /* copies what is in the folder; what was copied, said for the player */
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

    /* breadth first from the picked folder: the files of the first folder holding a file named
     * file (file != null), or the files of the first folder named dir; null if none */
    private List<Doc> find(String rootId, String file, String dir) {
        List<String> level = new ArrayList<String>();
        level.add(rootId);
        for (int depth = 0; depth <= MAX_DEPTH && !level.isEmpty() && budget > 0; depth++) {
            List<String> next = new ArrayList<String>();
            for (String id : level) {
                List<Doc> docs = list(id);
                for (Doc d : docs) {
                    if (file != null && !d.dir && d.name.equalsIgnoreCase(file)) return docs;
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
        for (String[] g : GAMES) {
            budget = MAX_ENTRIES;
            List<Doc> docs = find(rootId, g[2], null);
            if (docs == null) continue;
            File dst = new File(ctx.getFilesDir(), g[0]), tmp = new File(ctx.getFilesDir(), g[0] + ".new");
            deleteTree(tmp);
            if (!tmp.mkdirs()) throw new IOException("cannot make " + tmp);
            int n = 0;
            for (Doc d : docs) {
                if (d.dir) continue;
                String up = d.name.toUpperCase(Locale.ROOT);
                boolean want = up.equals(g[2]);
                for (int k = 3; k < g.length && !want; k++) want = up.endsWith(g[k]);
                if (!want) continue;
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

    /* the tracks, and music.ini (their [music] mapping: the app's own mmdos-duo.ini can't be edited) */
    private static final String[] MUSIC_TYPES = { ".OGG", ".OGA", ".MP3", ".FLAC", ".WAV", ".INI" };

    /* the music folder's tracks to files/music (in place of what was there); the count, -1 if none */
    private int copyMusic(String rootId) throws Exception {
        List<Doc> docs = find(rootId, null, "music");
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

    static void deleteTree(File f) {
        File[] kids = f.listFiles();
        if (kids != null) for (File k : kids) deleteTree(k);
        f.delete();
    }
}
