package io.github.killex8569.orpheus;

import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.ServiceConnection;
import android.net.Uri;
import android.os.Bundle;
import android.os.IBinder;

import org.qtproject.qt.android.bindings.QtActivity;

// Sous-classe minimale de QtActivity pour capter les liens profonds orpheus://collab
// et arrêter complètement le processus à la fermeture (swipe depuis les récents).
public class OrpheusActivity extends QtActivity {
    private boolean taskWatcherBound = false;
    private final ServiceConnection taskWatcherConn = new ServiceConnection() {
        @Override
        public void onServiceConnected(ComponentName name, IBinder service) {
        }

        @Override
        public void onServiceDisconnected(ComponentName name) {
        }
    };

    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Intent watcher = new Intent(this, OrpheusTaskWatcher.class);
        try {
            taskWatcherBound = bindService(watcher, taskWatcherConn, Context.BIND_AUTO_CREATE);
        } catch (Throwable ignore) {
        }
        try {
            startService(watcher);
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

    @Override
    protected void onDestroy() {
        if (taskWatcherBound) {
            taskWatcherBound = false;
            try {
                unbindService(taskWatcherConn);
            } catch (Throwable ignore) {
            }
        }
        final boolean changing = isChangingConfigurations();
        super.onDestroy();
        if (!changing)
            OrpheusAndroid.shutdownCompletely(this);
    }

    private void handleDeepLink(Intent intent) {
        if (intent == null)
            return;
        Uri data = intent.getData();
        if (data != null && "orpheus".equalsIgnoreCase(data.getScheme()))
            OrpheusAndroid.setPendingDeepLink(data.toString());
    }
}
