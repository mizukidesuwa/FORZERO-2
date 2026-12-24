package org.forzero.ride;

import java.io.*;
import java.nio.file.*;
import java.nio.file.attribute.FileTime;
import java.util.Arrays;
import java.util.zip.ZipFile;

/** Exercise the exact install path against a signed APK without requiring Android UI. */
public final class VerifyInstall {
    private static void check(boolean ok,String why) throws IOException {
        if (!ok) throw new IOException(why);
    }

    // Write only to a fresh build fixture, never an existing install.
    private static void upgrade(Path home,ContentInstall.Source apk) throws IOException {
        Path content=home.resolve("content"), map=content.resolve("assets/maps/whut");
        String[] keep={"saves/profile.json","saves/phone.json","saves/audio/gate.wav",
            "saves/maps/example.json","saves/stories/ride.json","saves/records/time.json",
            "content/assets/maps/whut/scene.fzmesh","content/assets/maps/whut/signs.fzsg",
            "content/unlisted.dat"};
        for (String name:keep) {
            Path file=home.resolve(name);
            Files.createDirectories(file.getParent());
            Files.writeString(file,name,StandardOpenOption.CREATE_NEW);
        }
        Path scene=map.resolve("scene.fzmb"),world=map.resolve("world.fzwq");
        byte[] good=Files.readAllBytes(scene),bad=good.clone();
        bad[100]^=1;
        Files.write(scene,bad);
        Files.delete(world);
        Files.writeString(content.resolve(".installed"),"obsolete assets/maps/whut/scene.fzmesh\n");
        try {
            ContentInstall.ensure(home,name -> {
                if (name.endsWith("world.fzwq")) throw new InterruptedIOException();
                return apk.open(name);
            },p -> {},2,false);
            throw new IOException("Interrupted update appeared complete");
        } catch (InterruptedIOException expected) {
            check(!Files.exists(content.resolve(".installed")),"Stale marker");
        }
        ContentInstall.ensure(home,apk,p -> {},2,false);
        check(Files.isRegularFile(world) && Arrays.equals(good,Files.readAllBytes(scene)),"Upgrade failed");
        // Equal size and timestamp: both a new build and manual repair must still detect damage.
        for (boolean manual:new boolean[]{false,true}) {
            FileTime stamp=Files.getLastModifiedTime(scene);
            Files.write(scene,bad);
            Files.setLastModifiedTime(scene,stamp);
            check(ContentInstall.ensure(home,apk,p -> {},3,manual)==1 &&
                Arrays.equals(good,Files.readAllBytes(scene)),"Same-size corruption");
        }
        for (String name:keep)
            check(Files.readString(home.resolve(name)).equals(name),"Changed private data "+name);
        System.out.println("Verified legacy files, interrupted upgrade, same-size repair and player data");
    }

    public static void main(String[] args) throws IOException {
        Path home=Paths.get(args[1]);
        boolean fresh=Files.notExists(home);
        try (ZipFile zip=new ZipFile(args[0])) {
            ContentInstall.Source apk=name -> zip.getInputStream(zip.getEntry("assets/"+name));
            ContentInstall.ensure(home,apk,percent -> {},1,false);
            if (fresh) upgrade(home,apk);
            ContentInstall.ensure(home,name -> {
                if (!name.equals("content.txt")) throw new IOException("Reinstall attempted "+name);
                return apk.open(name);
            },percent -> {throw new AssertionError("Unnecessary full check");},fresh?3:1,false);
            System.out.println("Verified content hashes and warm start");
        }
    }
}
