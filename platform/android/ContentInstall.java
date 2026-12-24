package org.forzero.ride;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.function.IntConsumer;

/** The APK manifest is signed with the game. Stage each changed file on the same volume,
 *  verify its digest, then rename. An interrupted installation resumes on next launch.
 *  Only files below content/ are managed. Saves are in a separate sibling directory. */
final class ContentInstall {
    interface Source { InputStream open(String name) throws IOException; }

    private static final class Entry {
        final String hash, name;
        final long size;
        Entry(String line) throws IOException {
            String[] fields = line.split(" ",3);
            if (fields.length != 3 || !fields[0].matches("[0-9a-f]{64}") ||
                !fields[1].matches("[0-9]{1,12}") || !fields[2].matches("[a-zA-Z0-9._/-]+"))
                throw new IOException("Invalid content index");
            hash = fields[0];
            size = Long.parseLong(fields[1]);
            name = fields[2];
        }
    }

    private static String hex(byte[] bytes) {
        StringBuilder s = new StringBuilder();
        for (byte b:bytes) {
            s.append(Character.forDigit((b>>>4)&15,16));
            s.append(Character.forDigit(b&15,16));
        }
        return s.toString();
    }

    // Only the signed APK supplies paths. Never use the old index as a deletion list.
    private static byte[] snapshot(Path root, ArrayList<Entry> entries, long build) throws IOException {
        StringBuilder text=new StringBuilder("FZ2 ").append(build).append('\n');
        for (Entry e:entries) {
            Path file=root.resolve(e.name);
            if (!Files.isRegularFile(file,LinkOption.NOFOLLOW_LINKS) || Files.size(file)!=e.size) return null;
            text.append(e.hash).append(' ').append(e.size).append(' ')
                .append(Files.getLastModifiedTime(file).toMillis()).append(' ').append(e.name).append('\n');
        }
        return text.toString().getBytes(StandardCharsets.UTF_8);
    }

    static int ensure(Path home, Source source, IntConsumer progress, long build, boolean full) throws IOException {
        Path root = home.resolve("content");
        Files.createDirectories(root);
        Path index = root.resolve(".installed");
        ArrayList<Entry> entries = new ArrayList<>();
        try (BufferedReader r = new BufferedReader(new InputStreamReader(
                 source.open("content.txt"), StandardCharsets.UTF_8))) {
            String line;
            while ((line=r.readLine())!=null) {
                Entry e = new Entry(line);
                Path file = root.resolve(e.name).normalize();
                if (!file.startsWith(root) || !file.equals(root.resolve(e.name))) throw new IOException("Invalid content path");
                entries.add(e);
            }
        }
        if (entries.isEmpty()) throw new IOException("Empty content index");
        if (!full && Files.isRegularFile(index,LinkOption.NOFOLLOW_LINKS)) {
            byte[] current=snapshot(root,entries,build);
            if (current!=null && Files.size(index)==current.length &&
                Arrays.equals(current,Files.readAllBytes(index))) return 0;
        }
        MessageDigest sha;
        try { sha=MessageDigest.getInstance("SHA-256"); }
        catch (NoSuchAlgorithmException e) { throw new IOException(e); }
        byte[] buf=new byte[256*1024];
        ArrayList<Entry> pending = new ArrayList<>();
        long total=0;
        progress.accept(0);
        for (Entry e:entries) {
            Path file=root.resolve(e.name);
            if (Files.isRegularFile(file,LinkOption.NOFOLLOW_LINKS) && Files.size(file)==e.size) {
                sha.reset();
                try (InputStream in=Files.newInputStream(file)) {
                    int n;
                    while ((n=in.read(buf))!=-1) sha.update(buf,0,n);
                }
                if (e.hash.equals(hex(sha.digest()))) continue;
            }
            total+=e.size;
            pending.add(e);
        }
        int last=-1;
        long done=0;
        // Invalidate the old index before changing any files, including same-size replacements.
        Files.deleteIfExists(index);
        for (Entry e:pending) {
            Path target=root.resolve(e.name);
            Files.createDirectories(target.getParent());
            Path temp=Files.createTempFile(target.getParent(),".fz-install-", ".partial");
            long length=0;
            sha.reset();
            try {
                try (InputStream in=source.open("content/"+e.name); OutputStream out=Files.newOutputStream(temp)) {
                    int n;
                    while ((n=in.read(buf))!=-1) {
                        length+=n;
                        done+=n;
                        if (length>e.size) throw new IOException("Content exceeds length");
                        sha.update(buf,0,n);
                        out.write(buf,0,n);
                        int percent=(int)(100*done/Math.max(total,1));
                        if (percent!=last) { progress.accept(percent); last=percent; }
                    }
                }
                if (length!=e.size || !e.hash.equals(hex(sha.digest())))
                    throw new IOException("Content mismatch " + e.name);
                Files.move(temp,target,StandardCopyOption.ATOMIC_MOVE,StandardCopyOption.REPLACE_EXISTING);
            } finally { Files.deleteIfExists(temp); }
        }
        byte[] current=snapshot(root,entries,build);
        if (current==null) throw new IOException("Incomplete content installation");
        Path marker=Files.createTempFile(root,".fz-install-", ".ready");
        try {
            Files.write(marker,current);
            Files.move(marker,index,StandardCopyOption.ATOMIC_MOVE,StandardCopyOption.REPLACE_EXISTING);
        } finally { Files.deleteIfExists(marker); }
        return pending.size();
    }
}
