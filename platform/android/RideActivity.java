package org.forzero.ride;

import android.content.Intent;
import android.graphics.Color;
import android.view.Gravity;
import android.view.ViewGroup;
import android.widget.TextView;
import android.app.AlertDialog;
import android.content.pm.PackageManager;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import org.libsdl.app.SDLActivity;
import java.io.IOException;

/** SDL runs main on a worker, so first-time installation never blocks the UI thread. */
public class RideActivity extends SDLActivity {
    public boolean hasOutsideAudio() {
        android.media.AudioManager audio = (android.media.AudioManager) getSystemService(AUDIO_SERVICE);
        return audio != null && (audio.isMusicActive() || audio.getMode() != android.media.AudioManager.MODE_NORMAL);
    }

    public boolean shareChallenge(byte[] json, boolean result) {
        try {
            Intent chooser = ChallengeProvider.chooser(this, json, result);
            runOnUiThread(() -> {
                if (isFinishing() || isDestroyed()) return;
                try { startActivity(chooser); }
                catch (android.content.ActivityNotFoundException e) {
                    android.widget.Toast.makeText(this, "无法打开分享面板，请另存文件", android.widget.Toast.LENGTH_LONG).show();
                }
            });
            return true;
        } catch (IOException | SecurityException e) {
            return false;
        }
    }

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
            status.setText("FORZERO 2\n\n" + (percent==0 ? "正在检查官方资源…" : "正在更新官方资源   " + percent + "%"));
        });
    }

    private int install(boolean full) throws IOException {
        try {
            long build=getPackageManager().getPackageInfo(getPackageName(),0).getLongVersionCode();
            return ContentInstall.ensure(getFilesDir().toPath(), name -> getAssets().open(name), this::progress,build,full);
        } catch (PackageManager.NameNotFoundException e) {
            throw new IOException(e);
        } finally {
            runOnUiThread(() -> {
                if (status != null && status.getParent() instanceof ViewGroup)
                    ((ViewGroup)status.getParent()).removeView(status);
                status=null;
            });
        }
    }

    // JNI entry point for the settings action and one automatic startup retry.
    public int repairContent() {
        try {
            int count=install(true);
            android.util.Log.i("FORZERO","Official resource check, repaired="+count);
            return count;
        } catch (IOException e) {
            android.util.Log.e("FORZERO","Resource repair failed",e);
            return -1;
        }
    }

    private boolean retryInstall() {
        CountDownLatch choice=new CountDownLatch(1);
        boolean[] retry={false};
        runOnUiThread(() -> {
            if (isFinishing() || isDestroyed()) { choice.countDown(); return; }
            new AlertDialog.Builder(this).setTitle("官方资源更新未完成")
                .setMessage("请检查剩余存储空间，再重试。个人存档和作品已保留，请勿卸载或清除应用数据。")
                .setPositiveButton("重新检查并修复",(dialog,button) -> retry[0]=true)
                .setNegativeButton("退出",null)
                .setOnDismissListener(dialog -> choice.countDown()).show();
        });
        try {
            while (!choice.await(250,TimeUnit.MILLISECONDS))
                if (isFinishing() || isDestroyed()) return false;
            return retry[0];
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            return false;
        }
    }

    @Override protected void main() {
        boolean retry=false;
        while (true) {
            try {
                install(retry);
                break;
            } catch (IOException e) {
                android.util.Log.e("FORZERO", "Content installation failed", e);
                if (!retryInstall()) return;
                retry=true;
            }
        }
        super.main();
    }
}
