package io.github.mmdosduo;

import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.provider.DocumentsContract;
import android.util.Log;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/* SDL runs platform/main.c's main() in libmain.so.
 *
 * The game folder: the game list asks for it (pickGameFolder, called from C). The user picks a
 * folder with the system's folder picker (Storage Access Framework, no storage permission). The
 * game folders in it (the one holding MM.EXE or MM3.EXE: the folder itself or up to two levels
 * down) are copied to the app's own files/mm1 and files/mm3, where the C side finds them. The
 * copy runs on its own thread and reports to C with nativeGameFolderStatus. The picked folder is
 * remembered (and the picker opens there next time). A folder named "music" in it (or up to two
 * levels down) is copied too, to files/music: the tracks for custom music (OGG, MP3, FLAC, WAV;
 * the names kept as they are, since the [music] mapping names them) and music.ini, the mapping. */
public class MainActivity extends SDLActivity {
    private static final String TAG = "mmdos-duo";
    private static final int REQ_PICK_FOLDER = 4711;
    private static final String PREFS = "mmdos-duo", PREF_TREE = "gameFolder";

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "main" };
    }

    /* busy: 1 while copying, 0 when done (then C looks for the games again); message: shown in the game list */
    public static native void nativeGameFolderStatus(int busy, String message);

    /* what each game reads: its EXE and its data files, by extension (any letter case) */
    private static final String[][] GAMES = {
        { "mm1", "Mega Man", "MM.EXE", ".FRM", ".BLK", ".BIN", ".SCN", ".STA" },
        { "mm3", "Mega Man 3", "MM3.EXE", ".VFR", ".ZBL", ".ZSC", ".STA" },
    };

    /* called from C, on SDL's thread */
    public void pickGameFolder() {
        runOnUiThread(new Runnable() {
            @Override public void run() {
                Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
                String last = getSharedPreferences(PREFS, MODE_PRIVATE).getString(PREF_TREE, null);
                if (last != null && Build.VERSION.SDK_INT >= 26) {
                    try {
                        Uri t = Uri.parse(last);
                        i.putExtra(DocumentsContract.EXTRA_INITIAL_URI,
                                   DocumentsContract.buildDocumentUriUsingTree(t, DocumentsContract.getTreeDocumentId(t)));
                    } catch (Exception e) { /* no starting place then */ }
                }
                try {
                    startActivityForResult(i, REQ_PICK_FOLDER);
                } catch (Exception e) {
                    nativeGameFolderStatus(0, "This device has no folder picker.");
                }
            }
        });
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != REQ_PICK_FOLDER) return;
        if (resultCode != RESULT_OK || data == null || data.getData() == null) {
            nativeGameFolderStatus(0, "");
            return;
        }
        final Uri tree = data.getData();
        try {
            getContentResolver().takePersistableUriPermission(tree, Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (Exception e) { /* the copy works without it */ }
        getSharedPreferences(PREFS, MODE_PRIVATE).edit().putString(PREF_TREE, tree.toString()).apply();
        nativeGameFolderStatus(1, "Copying the game files...");
        new Thread(new Runnable() {
            @Override public void run() {
                String msg;
                try {
                    msg = copyGames(tree);
                } catch (Exception e) {
                    Log.e(TAG, "copying the game files", e);
                    msg = "Could not copy the game files: " + e.getMessage();
                }
                nativeGameFolderStatus(0, msg);
            }
        }).start();
    }

    private static final class Doc {
        final String id, name; final boolean dir;
        Doc(String id, String name, boolean dir) { this.id = id; this.name = name; this.dir = dir; }
    }

    private List<Doc> listDocs(Uri tree, String parentId) {
        List<Doc> out = new ArrayList<Doc>();
        Uri kids = DocumentsContract.buildChildDocumentsUriUsingTree(tree, parentId);
        String[] cols = { DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                          DocumentsContract.Document.COLUMN_MIME_TYPE };
        Cursor c = getContentResolver().query(kids, cols, null, null, null);
        if (c == null) return out;
        try {
            while (c.moveToNext()) {
                String name = c.getString(1);
                if (name == null) continue;
                out.add(new Doc(c.getString(0), name, DocumentsContract.Document.MIME_TYPE_DIR.equals(c.getString(2))));
            }
        } finally {
            c.close();
        }
        return out;
    }

    /* the files of the first folder, breadth first, that holds exe; null if none */
    private List<Doc> findGameDir(Uri tree, String rootId, String exe) {
        List<String> level = new ArrayList<String>();
        level.add(rootId);
        for (int depth = 0; depth <= 2 && !level.isEmpty(); depth++) {
            List<String> next = new ArrayList<String>();
            for (String id : level) {
                List<Doc> docs = listDocs(tree, id);
                for (Doc d : docs) if (!d.dir && d.name.equalsIgnoreCase(exe)) return docs;
                for (Doc d : docs) if (d.dir && !d.name.startsWith(".")) next.add(d.id);
            }
            level = next;
        }
        return null;
    }

    /* the first folder named name (any case), breadth first, up to two levels down; null if none */
    private Doc findNamedDir(Uri tree, String rootId, String name) {
        List<String> level = new ArrayList<String>();
        level.add(rootId);
        for (int depth = 0; depth <= 2 && !level.isEmpty(); depth++) {
            List<String> next = new ArrayList<String>();
            for (String id : level) {
                List<Doc> docs = listDocs(tree, id);
                for (Doc d : docs) if (d.dir && d.name.equalsIgnoreCase(name)) return d;
                for (Doc d : docs) if (d.dir && !d.name.startsWith(".")) next.add(d.id);
            }
            level = next;
        }
        return null;
    }

    /* the tracks, and music.ini (their [music] mapping: the app's own mmdos-duo.ini can't be edited) */
    private static final String[] MUSIC_TYPES = { ".OGG", ".OGA", ".MP3", ".FLAC", ".WAV", ".INI" };

    /* the music folder's tracks to files/music (in place of what was there); the count, -1 if none */
    private int copyMusic(Uri tree, String rootId, byte[] buf) throws Exception {
        Doc dir = findNamedDir(tree, rootId, "music");
        if (dir == null) return -1;
        File dst = new File(getFilesDir(), "music"), tmp = new File(getFilesDir(), "music.new");
        deleteTree(tmp);
        if (!tmp.mkdirs()) throw new Exception("cannot make " + tmp);
        int n = 0;
        for (Doc d : listDocs(tree, dir.id)) {
            if (d.dir || d.name.contains("/")) continue;
            String up = d.name.toUpperCase(Locale.ROOT);
            boolean want = false;
            for (String t : MUSIC_TYPES) want |= up.endsWith(t);
            if (!want) continue;
            copyDoc(tree, d, new File(tmp, d.name), buf);
            n++;
        }
        deleteTree(dst);
        if (!tmp.renameTo(dst)) throw new Exception("cannot rename " + tmp);
        return n;
    }

    private void copyDoc(Uri tree, Doc d, File to, byte[] buf) throws Exception {
        InputStream in = getContentResolver().openInputStream(DocumentsContract.buildDocumentUriUsingTree(tree, d.id));
        if (in == null) throw new Exception("cannot read " + d.name);
        OutputStream out = null;
        try {
            out = new FileOutputStream(to);
            for (int r; (r = in.read(buf)) > 0; ) out.write(buf, 0, r);
        } finally {
            in.close();
            if (out != null) out.close();
        }
    }

    private String copyGames(Uri tree) throws Exception {
        String rootId = DocumentsContract.getTreeDocumentId(tree);
        StringBuilder msg = new StringBuilder();
        byte[] buf = new byte[65536];
        for (String[] g : GAMES) {
            List<Doc> docs = findGameDir(tree, rootId, g[2]);
            if (docs == null) continue;
            /* into <id>.new, then in place of <id>, so a failed copy leaves the old one */
            File dst = new File(getFilesDir(), g[0]), tmp = new File(getFilesDir(), g[0] + ".new");
            deleteTree(tmp);
            if (!tmp.mkdirs()) throw new Exception("cannot make " + tmp);
            int n = 0;
            for (Doc d : docs) {
                if (d.dir) continue;
                String up = d.name.toUpperCase(Locale.ROOT);
                boolean want = up.equals(g[2]);
                for (int k = 3; k < g.length && !want; k++) want = up.endsWith(g[k]);
                if (!want) continue;
                copyDoc(tree, d, new File(tmp, up), buf);
                n++;
            }
            deleteTree(dst);
            if (!tmp.renameTo(dst)) throw new Exception("cannot rename " + tmp);
            if (msg.length() > 0) msg.append(", ");
            msg.append(g[1]).append(" (").append(n).append(" files)");
        }
        if (msg.length() == 0) return "No MM.EXE or MM3.EXE in that folder or two levels down.";
        int tracks = copyMusic(tree, rootId, buf);
        if (tracks >= 0) msg.append(", music (").append(tracks).append(" tracks)");
        return "Copied " + msg + ".";
    }

    private static void deleteTree(File f) {
        File[] kids = f.listFiles();
        if (kids != null) for (File k : kids) deleteTree(k);
        f.delete();
    }
}
