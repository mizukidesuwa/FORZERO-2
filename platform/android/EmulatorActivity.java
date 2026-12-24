package org.forzero.ride;

import android.util.Log;
import java.nio.file.Files;
import java.nio.file.Path;
import java.io.IOException;
import java.util.List;

/** Only compiled into the disposable emulator APK. Input lives in the app's
 * private directory. No intent extras, URI or storage permissions. */
public final class EmulatorActivity extends RideActivity {
    @Override protected String[] getArguments() {
        Path request = getFilesDir().toPath().resolve("qa/args.txt");
        if (!Files.exists(request)) return super.getArguments();
        try {
            List<String> args = Files.readAllLines(request);
            Files.delete(request);
            return args.toArray(new String[0]);
        } catch (IOException e) {
            Log.e("FORZERO", "Missing emulator test arguments", e);
            return super.getArguments();
        }
    }
}
