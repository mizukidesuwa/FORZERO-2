package org.forzero.ride;

import java.io.*;
import java.nio.file.*;
import java.util.zip.ZipFile;

/** Exercise the exact install path against a signed APK without requiring Android UI. */
public final class VerifyInstall {
    public static void main(String[] args) throws IOException {
        Path home=Paths.get(args[1]);
        try (ZipFile zip=new ZipFile(args[0])) {
            ContentInstall.Source apk=name -> zip.getInputStream(zip.getEntry("assets/"+name));
            ContentInstall.ensure(home,apk,percent -> {});
            ContentInstall.ensure(home,name -> {
                if (!name.equals("content.txt")) throw new IOException("Reinstall attempted "+name);
                return apk.open(name);
            },percent -> {});
            System.out.println("Verified content hashes and warm start");
        }
    }
}
