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

    private int dp(int x) {
        return (int)(x * getResources().getDisplayMetrics().density + 0.5f);
    }

    @Override public void onCreate(Bundle b) {
        super.onCreate(b);
        ui();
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
        status.setText("اختر نموذج GGUF من هاتفك لبدء التشغيل المحلي.");
        status.setTextColor(Color.DKGRAY);
        root.addView(status);

        Button pick = new Button(this);
        pick.setText("اختيار نموذج GGUF");
        root.addView(pick);
        pick.setOnClickListener(v -> choose());

        ScrollView sc = new ScrollView(this);
        chat = new TextView(this);
        chat.setText("مرحباً! بعد تحميل النموذج يمكنك طرح الأسئلة دون إنترنت.\n");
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
        root.addView(send);
        send.setOnClickListener(v -> ask());
        setContentView(root);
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
        status.setText("جارٍ نسخ النموذج...");
        worker.execute(() -> {
            try {
                File f = new File(getFilesDir(), "model.gguf");
                try (InputStream in = getContentResolver().openInputStream(u);
                     FileOutputStream out = new FileOutputStream(f)) {
                    if (in == null) throw new Exception("تعذر فتح الملف");
                    byte[] b = new byte[1024 * 1024];
                    int n;
                    while ((n = in.read(b)) != -1) out.write(b, 0, n);
                }
                runOnUiThread(() -> status.setText("جارٍ تحميل النموذج؛ انتظر..."));
                String s = nativeLoadModel(f.getAbsolutePath());
                runOnUiThread(() -> status.setText(s));
            } catch (Exception e) {
                runOnUiThread(() -> status.setText("فشل تجهيز النموذج: " + e.getMessage()));
            }
        });
    }

    // Called by JNI to show which stage of inference is running.
    private void onNativeProgress(String message) {
        runOnUiThread(() -> status.setText(message));
    }

    private void ask() {
        String q = input.getText().toString().trim();
        if (q.isEmpty() || !send.isEnabled()) return;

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
                send.setEnabled(true);
            });
        });
    }

    @Override protected void onDestroy() {
        super.onDestroy();
        worker.shutdown();
    }
}
