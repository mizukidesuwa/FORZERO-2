package org.forzero.ride;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.ArrayList;
import java.util.HashMap;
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

    static void ensure(Path home, Source source, IntConsumer progress) throws IOException {
        Path root = home.resolve("content");
        Files.createDirectories(root);
        Path index = root.resolve(".installed");
        HashMap<String,String> previous = new HashMap<>();
        if (Files.isRegularFile(index)) {
            for (String line: Files.readAllLines(index,StandardCharsets.UTF_8)) {
                String[] pair = line.split(" ",2);
                if (pair.length == 2) previous.put(pair[1],pair[0]);
            }
        }
        ArrayList<Entry> pending = new ArrayList<>();
        ArrayList<String> entries = new ArrayList<>();
        long total=0;
        try (BufferedReader r = new BufferedReader(new InputStreamReader(
                 source.open("content.txt"), StandardCharsets.UTF_8))) {
            String line;
            while ((line=r.readLine())!=null) {
                Entry e = new Entry(line);
                Path file = root.resolve(e.name).normalize();
                if (!file.startsWith(root) || !file.equals(root.resolve(e.name))) throw new IOException("Invalid content path");
                entries.add(e.hash + " " + e.name);
                if (e.hash.equals(previous.get(e.name)) && Files.isRegularFile(file) && Files.size(file)==e.size)
                    continue;
                total+=e.size;
                pending.add(e);
            }
        }
        if (entries.isEmpty()) throw new IOException("Empty content index");
        if (pending.isEmpty()) return;
        MessageDigest sha;
        try { sha=MessageDigest.getInstance("SHA-256"); }
        catch (NoSuchAlgorithmException e) { throw new IOException(e); }
        byte[] buf=new byte[256*1024];
        int last=-1;
        long done=0;
        // Invalidate the old index before changing any files, including same-size replacements.
        Files.deleteIfExists(index);
        for (Entry e:pending) {
            Path target=root.resolve(e.name);
            Files.createDirectories(target.getParent());
            Path temp=target.resolveSibling(target.getFileName()+".partial");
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
        Path marker=root.resolve(".ready");
        Files.write(marker,entries,StandardCharsets.UTF_8);
        Files.move(marker,index,StandardCopyOption.ATOMIC_MOVE,StandardCopyOption.REPLACE_EXISTING);
    }
}
