package io.github.killex8569.orpheus;

import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;

import org.qtproject.qt.android.bindings.QtActivity;

// Sous-classe minimale de QtActivity pour capter les liens profonds orpheus://collab.
public class OrpheusActivity extends QtActivity {
    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        try {
            startService(new Intent(this, OrpheusTaskWatcher.class));
        } catch (Throwable ignore) {
        }
        handleDeepLink(getIntent());
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        handleDeepLink(intent);
    }

    private void handleDeepLink(Intent intent) {
        if (intent == null)
            return;
        Uri data = intent.getData();
        if (data != null && "orpheus".equalsIgnoreCase(data.getScheme()))
            OrpheusAndroid.setPendingDeepLink(data.toString());
    }
}
