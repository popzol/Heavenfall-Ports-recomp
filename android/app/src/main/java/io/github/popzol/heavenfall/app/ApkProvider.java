package io.github.popzol.heavenfall.app;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;

import java.io.File;
import java.io.FileNotFoundException;

import io.github.popzol.heavenfall.ApkProviderRules;

/**
 * Gives Android's installer the APK the update job downloaded (B367, Install the new version): the job's downloads
 * folder is the only one shown, read-only, one APK by its plain name ({@link ApkProviderRules}), and only through the
 * permission {@code Intent.FLAG_GRANT_READ_URI_PERMISSION} grants the installer for that one address. It does the
 * work of a FileProvider limited to that folder; the app carries no AndroidX, which FileProvider would need.
 */
public final class ApkProvider extends ContentProvider {
    // (the authority is the application id plus ".apkfiles", as the manifest declares it: ${applicationId}.apkfiles)
    private static final String AUTHORITY_SUFFIX = ".apkfiles";
    static final String MIME = "application/vnd.android.package-archive";

    /** The address of the APK {@code name} in the job's downloads. */
    static Uri uri(Context c, String name) {
        return new Uri.Builder().scheme("content").authority(c.getPackageName() + AUTHORITY_SUFFIX).appendPath(name).build();
    }

    private File file(Uri uri) {
        Context c = getContext();
        if (c == null || uri == null || uri.getPathSegments().size() != 1) return null;
        return ApkProviderRules.resolve(Locations.places(c).downloads, uri.getLastPathSegment());
    }

    @Override
    public boolean onCreate() {
        return true;
    }

    @Override
    public String getType(Uri uri) {
        return MIME;
    }

    @Override
    public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        File file = "r".equals(mode) ? file(uri) : null;
        if (file == null) throw new FileNotFoundException("no such file");
        return ParcelFileDescriptor.open(file, ParcelFileDescriptor.MODE_READ_ONLY);
    }

    @Override
    public Cursor query(Uri uri, String[] projection, String selection, String[] args, String order) {
        File file = file(uri);
        if (file == null) return null;
        String[] columns = projection != null ? projection : new String[] {OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE};
        Object[] row = new Object[columns.length];
        for (int i = 0; i < columns.length; i++) {
            row[i] = OpenableColumns.DISPLAY_NAME.equals(columns[i]) ? file.getName()
                    : OpenableColumns.SIZE.equals(columns[i]) ? (Object) file.length() : null;
        }
        MatrixCursor cursor = new MatrixCursor(columns, 1);
        cursor.addRow(row);
        return cursor;
    }

    @Override
    public Uri insert(Uri uri, ContentValues values) {
        return null;
    }

    @Override
    public int delete(Uri uri, String selection, String[] args) {
        return 0;
    }

    @Override
    public int update(Uri uri, ContentValues values, String selection, String[] args) {
        return 0;
    }
}
