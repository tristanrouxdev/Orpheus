package io.github.killex8569.orpheus;

import android.app.Service;
import android.content.Intent;
import android.os.IBinder;

// Service léger qui détecte le swipe de fermeture depuis les applications récentes
// et arrête complètement Orpheus (zéro processus zombie / zéro écran noir au redémarrage).
public class OrpheusTaskWatcher extends Service {
    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        return START_NOT_STICKY;
    }

    @Override
    public void onTaskRemoved(Intent rootIntent) {
        OrpheusAndroid.shutdownFromTaskRemoved(this);
        stopSelf();
        super.onTaskRemoved(rootIntent);
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }
}
