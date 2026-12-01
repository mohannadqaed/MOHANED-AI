package com.mohaned.ai;

import android.app.Activity;
import android.os.Bundle;
import android.graphics.Color;
import android.view.Gravity;
import android.widget.*;
import android.content.Intent;
import android.net.Uri;
import java.io.*;
import java.util.concurrent.*;

public class MainActivity extends Activity {
    static { System.loadLibrary("mohaned-jni"); }

    private native String nativeLoadModel(String path);
    private native String nativeGenerate(String prompt);

    private static final int PICK = 41;
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private TextView status, chat;
    private EditText input;
    private Button send;
    private volatile boolean modelReady = false;

    private int dp(int x) {
        return (int)(x * getResources().getDisplayMetrics().density + 0.5f);
    }

    @Override public void onCreate(Bundle b) {
        super.onCreate(b);
        ui();
        restoreSavedModel();
    }

    private void ui() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(1);
        root.setPadding(dp(16), dp(18), dp(16), dp(12));
        root.setBackgroundColor(Color.rgb(246,249,255));

        TextView title = new TextView(this);
        title.setText("MOHANED AI");
        title.setTextSize(26);
        title.setTextColor(Color.rgb(20,75,160));
        title.setTypeface(null, 1);
        title.setGravity(Gravity.CENTER);
        root.addView(title, new LinearLayout.LayoutParams(-1, dp(54)));

        status = new TextView(this);
        status.setText("جارٍ التحقق من النموذج المحفوظ...");
        status.setTextColor(Color.DKGRAY);
        root.addView(status);

        Button pick = new Button(this);
        pick.setText("اختيار نموذج GGUF");
        root.addView(pick);
        pick.setOnClickListener(v -> choose());

        ScrollView sc = new ScrollView(this);
        chat = new TextView(this);
        chat.setText("مرحباً! MOHANED AI يعمل محلياً على هاتفك.\n");
        chat.setTextSize(16);
        chat.setTextColor(Color.DKGRAY);
        chat.setPadding(dp(8), dp(12), dp(8), dp(12));
        sc.addView(chat);
        root.addView(sc, new LinearLayout.LayoutParams(-1, 0, 1));

        input = new EditText(this);
        input.setHint("اكتب سؤالك هنا...");
        input.setMinLines(2);
        root.addView(input);

        send = new Button(this);
        send.setText("إرسال");
        send.setEnabled(false);
        root.addView(send);
        send.setOnClickListener(v -> ask());
        setContentView(root);
    }

    private File savedModelFile() {
        return new File(getFilesDir(), "model.gguf");
    }

    // The GGUF is copied into app-private storage and is reloaded automatically
    // whenever Android recreates the app process after it is swiped from Recents.
    private void restoreSavedModel() {
        File f = savedModelFile();
        if (!f.isFile() || f.length() < 1024 * 1024) {
            status.setText("اختر نموذج GGUF لبدء التشغيل.");
            return;
        }
        status.setText("تم العثور على النموذج المحفوظ؛ جارٍ تحميله تلقائياً...");
        worker.execute(() -> loadModelFromFile(f));
    }

    private void loadModelFromFile(File f) {
        try {
            String result = nativeLoadModel(f.getAbsolutePath());
            modelReady = result != null && result.startsWith("تم تحميل النموذج");
            runOnUiThread(() -> {
                status.setText(result == null ? "تعذر تحميل النموذج." : result);
                send.setEnabled(modelReady);
            });
        } catch (Throwable e) {
            modelReady = false;
            runOnUiThread(() -> status.setText("فشل تحميل النموذج: " +
                e.getClass().getSimpleName() + " - " + e.getMessage()));
        }
    }

    private void choose() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        startActivityForResult(i, PICK);
    }

    @Override protected void onActivityResult(int r, int result, Intent d) {
        super.onActivityResult(r, result, d);
        if (r != PICK || result != RESULT_OK || d == null || d.getData() == null) return;
        Uri u = d.getData();
        status.setText("جارٍ نسخ النموذج إلى مساحة التطبيق...");
        send.setEnabled(false);
        modelReady = false;
        worker.execute(() -> {
            try {
                File f = savedModelFile();
                try (InputStream in = getContentResolver().openInputStream(u);
                     FileOutputStream out = new FileOutputStream(f)) {
                    if (in == null) throw new Exception("تعذر فتح ملف النموذج");
                    byte[] b = new byte[1024 * 1024];
                    int n;
                    while ((n = in.read(b)) != -1) out.write(b, 0, n);
                    out.getFD().sync();
                }
                runOnUiThread(() -> status.setText("اكتمل النسخ؛ جارٍ تحميل النموذج..."));
                loadModelFromFile(f);
            } catch (Exception e) {
                modelReady = false;
                runOnUiThread(() -> {
                    status.setText("فشل تجهيز النموذج: " + e.getMessage());
                    send.setEnabled(false);
                });
            }
        });
    }

    private void onNativeProgress(String message) {
        runOnUiThread(() -> status.setText(message));
    }

    private void ask() {
        String q = input.getText().toString().trim();
        if (q.isEmpty() || !send.isEnabled() || !modelReady) return;

        input.setText("");
        chat.append("\nأنت: " + q + "\nMOHANED AI: جارٍ التفكير...\n");
        send.setEnabled(false);
        status.setText("بدء تشغيل النموذج...");
        worker.execute(() -> {
            String answer;
            try {
                answer = nativeGenerate(q);
                if (answer == null || answer.trim().isEmpty()) answer = "لم تصل إجابة من المحرك.";
            } catch (Throwable e) {
                answer = "حدث خطأ في المحرك: " + e.getClass().getSimpleName() + " - " + e.getMessage();
            }
            final String result = answer;
            runOnUiThread(() -> {
                chat.append(result + "\n");
                status.setText("انتهت المعالجة.");
                send.setEnabled(modelReady);
            });
        });
    }

    @Override protected void onDestroy() {
        super.onDestroy();
        worker.shutdown();
    }
}
