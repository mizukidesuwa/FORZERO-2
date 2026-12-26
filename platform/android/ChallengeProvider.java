package org.forzero.ride;

import android.content.ClipData;
import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import java.io.File;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.StandardOpenOption;
import java.util.UUID;
import java.util.regex.Pattern;

/** Only the immutable copy explicitly chosen on the review screen is shared. */
public final class ChallengeProvider extends ContentProvider {
    private static final String MIME = "application/json";
    private static final Pattern NAME = Pattern.compile("FORZERO-(BudgetChallenge|ChallengeResult)-[0-9a-f-]{36}\\.json");
    private static File directory(Context context) {
        return new File(context.getCacheDir(), "shared-challenges");
    }

    static Intent chooser(Context context, byte[] json, boolean result) throws IOException {
        if (json.length == 0 || json.length > 1024 * 1024) throw new IOException("Invalid size");
        File dir = directory(context);
        Files.createDirectories(dir.toPath());
        File[] old = dir.listFiles();
        long cutoff = System.currentTimeMillis() - 86400000L;
        if (old != null) for (File f : old) {
            if (NAME.matcher(f.getName()).matches() && f.lastModified() < cutoff && f.isFile())
                f.delete();
        }
        String name = (result ? "FORZERO-ChallengeResult-" : "FORZERO-BudgetChallenge-") + UUID.randomUUID() + ".json";
        Files.write(new File(dir, name).toPath(), json, StandardOpenOption.CREATE_NEW);
        Uri uri = new Uri.Builder().scheme("content").authority(context.getPackageName()+".challenge").appendPath(name).build();
        Intent send = new Intent(Intent.ACTION_SEND).setType(MIME).putExtra(Intent.EXTRA_STREAM, uri);
        send.setClipData(ClipData.newUri(context.getContentResolver(), name, uri));
        send.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        return Intent.createChooser(send, "分享挑战文件");
    }

    private File resolve(Uri uri) {
        String name = uri.getLastPathSegment();
        if (uri.getPathSegments().size() != 1 || name == null || !NAME.matcher(name).matches()) return null;
        File file = new File(directory(getContext()), name);
        return file.isFile() && !Files.isSymbolicLink(file.toPath()) ? file : null;
    }
    @Override public boolean onCreate() { return true; }
    @Override public String getType(Uri uri) { return resolve(uri) == null ? null : MIME; }
    @Override public Cursor query(Uri uri, String[] columns, String selection, String[] args, String order) {
        File file = resolve(uri);
        if (file == null) return null;
        if (columns == null) columns = new String[]{OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE};
        MatrixCursor cursor = new MatrixCursor(columns, 1);
        MatrixCursor.RowBuilder row = cursor.newRow();
        for (String column : columns) {
            if (OpenableColumns.DISPLAY_NAME.equals(column)) row.add(file.getName());
            else if (OpenableColumns.SIZE.equals(column)) row.add(file.length());
            else row.add(null);
        }
        return cursor;
    }
    @Override public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        File file = resolve(uri);
        if (file == null || !"r".equals(mode)) throw new FileNotFoundException();
        return ParcelFileDescriptor.open(file, ParcelFileDescriptor.MODE_READ_ONLY);
    }
    @Override public Uri insert(Uri uri, ContentValues values) { throw new UnsupportedOperationException(); }
    @Override public int delete(Uri uri, String selection, String[] args) { throw new UnsupportedOperationException(); }
    @Override public int update(Uri uri, ContentValues values, String selection, String[] args) { throw new UnsupportedOperationException(); }
}
