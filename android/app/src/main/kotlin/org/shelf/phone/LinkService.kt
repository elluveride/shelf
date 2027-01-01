package org.shelf.phone

import android.app.Service
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.IBinder
import android.util.Log
import androidx.core.app.ServiceCompat

/** Keeps the app alive while it is paired. The type connectedDevice has no time limit. */
class LinkService : Service() {
    override fun onBind(i: Intent?): IBinder? = null

    override fun onStartCommand(i: Intent?, flags: Int, id: Int): Int {
        try {
            ServiceCompat.startForeground(this, Tell.LINE, hub.tell.lineNotification(), ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE)
        } catch (e: IllegalStateException) {       // not now, says Android: opening the app starts it again
            Log.w("Shelf", "service: ${e.javaClass.simpleName}")
            stopSelf()
            return START_NOT_STICKY
        }
        if (hub.settings.pc == null) stopSelf() else hub.serve()
        return START_STICKY
    }

    override fun onDestroy() = hub.pause()
}

/** After a restart of the phone and after an update of the app */
class Start : BroadcastReceiver() {
    override fun onReceive(c: Context, i: Intent) {
        if (i.action == Intent.ACTION_BOOT_COMPLETED || i.action == Intent.ACTION_MY_PACKAGE_REPLACED) c.hub.connect()
    }
}
