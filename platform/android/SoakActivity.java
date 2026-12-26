package org.forzero.ride;

import android.util.Log;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;

/** Dedicated, offline QA build. The only private input is a scenario name. */
public class SoakActivity extends RideActivity {
    private String[] arguments;

    protected int durationSeconds() { return 1801; }

    private String scenario() throws IOException {
        Path request=getFilesDir().toPath().resolve("qa/scenario.txt");
        if (!Files.exists(request)) return "baseline";
        if (Files.size(request)>16) throw new IOException("Invalid QA scenario length");
        String name=new String(Files.readAllBytes(request),StandardCharsets.US_ASCII).trim();
        if (!name.equals("baseline") && !name.equals("visual"))
            throw new IOException("Invalid QA scenario. Use baseline or visual.");
        Files.delete(request);
        return name;
    }

    @Override protected String[] getArguments() {
        if (arguments==null) throw new IllegalStateException("QA scenario has not been prepared");
        return arguments.clone();
    }

    @Override protected void main() {
        try {
            String name=scenario();
            Path qa=getFilesDir().toPath().resolve("qa");
            Files.createDirectories(qa);
            Path results=Files.createTempDirectory(qa,"run-");
            ArrayList<String> args=new ArrayList<>(Arrays.asList(
                "--endurance-seconds="+durationSeconds(),"--map=tai-tam-tuk",
                "--quality=standard","--render-scale=100","--fps-limit=60","--no-audio",
                "--sky=changing","--wind=2,0","--gusts","--day-minutes=6","--time=12:00"));
            if (name.equals("visual"))
                args.addAll(Arrays.asList("--sky-lighting","--surface-response","--transfer-lighting",
                                          "--motion-filter","--temporal","--place-dressing"));
            arguments=args.toArray(new String[0]);
            Files.write(results.resolve("args.txt"),args,StandardCharsets.UTF_8);
            Log.i("FORZERO","SOAK CHECK scenario="+name+" duration="+durationSeconds()+"s");
        } catch (IOException e) {
            Log.e("FORZERO","SOAK CHECK refused: "+e.getMessage());
            runOnUiThread(this::finish);
            return;
        }
        super.main();
    }
}
