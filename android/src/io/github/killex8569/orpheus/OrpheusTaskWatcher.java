package io.github.killex8569.orpheus;

import android.app.Service;
import android.content.Intent;
import android.os.Binder;
import android.os.IBinder;

// Service lié à l'activité qui détecte le swipe de fermeture depuis les applications récentes
// et arrête complètement Orpheus (zéro processus zombie / zéro écran noir au redémarrage).
public class OrpheusTaskWatcher extends Service {
    private final IBinder binder = new Binder();

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        return START_NOT_STICKY;
    }

    @Override
    public void onTaskRemoved(Intent rootIntent) {
        OrpheusAndroid.shutdownCompletely(this);
        stopSelf();
        super.onTaskRemoved(rootIntent);
    }

    @Override
    public IBinder onBind(Intent intent) {
        return binder;
    }
}
