package org.forzero.ride;

import android.content.Intent;
import android.graphics.Color;
import android.view.Gravity;
import android.view.ViewGroup;
import android.widget.TextView;
import android.widget.Toast;
import org.libsdl.app.SDLActivity;
import java.io.IOException;

/** SDL runs main on a worker, so first-time installation never blocks the UI thread. */
public class RideActivity extends SDLActivity {
    // SDL's Android picker sends the MIME type but omits the suggested name.
    @Override public void startActivityForResult(Intent intent, int requestCode) {
        if (Intent.ACTION_CREATE_DOCUMENT.equals(intent.getAction()) && !intent.hasExtra(Intent.EXTRA_TITLE)) {
            String name = nativeGetHint("FORZERO_EXPORT_NAME");
            if (name != null) intent.putExtra(Intent.EXTRA_TITLE, name);
        }
        super.startActivityForResult(intent, requestCode);
    }

    private TextView status;
    private void progress(int percent) {
        runOnUiThread(() -> {
            if (isFinishing() || isDestroyed()) return;
            if (status == null) {
                status = new TextView(this);
                status.setBackgroundColor(Color.rgb(8,14,26));
                status.setTextColor(Color.WHITE);
                status.setGravity(Gravity.CENTER);
                status.setTextSize(19);
                addContentView(status, new ViewGroup.LayoutParams(-1,-1));
            }
            status.setText("FORZERO 2\n\n正在准备八张地图   " + percent + "%");
        });
    }

    @Override protected void main() {
        try {
            ContentInstall.ensure(getFilesDir().toPath(), name -> getAssets().open(name), this::progress);
        } catch (IOException e) {
            android.util.Log.e("FORZERO", "Content installation failed", e);
            runOnUiThread(() -> Toast.makeText(getApplicationContext(),
                "地图安装失败，请检查存储空间后重新启动", Toast.LENGTH_LONG).show());
            return;
        }
        runOnUiThread(() -> {
            if (status != null && status.getParent() instanceof ViewGroup)
                ((ViewGroup)status.getParent()).removeView(status);
        });
        super.main();
    }
}
