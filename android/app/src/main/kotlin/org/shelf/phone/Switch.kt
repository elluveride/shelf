package org.shelf.phone

import android.Manifest.permission as P
import android.app.NotificationManager
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.provider.Settings as System

/** Access that Android gives only on a page of its own settings */
enum class Access(val say: String) {
    Notes("Android shows its own page next. Switch on Shelf there."),
    Focus("Android shows its own page next. Allow Shelf there."),
    Control("Android shows its page for accessibility next. Open Shelf there and switch it on."),
}

/** What can be turned on, with the sentence that is said before Android asks. All of it is off at first. */
enum class Switch(val title: String, val what: String, val why: String, val asks: List<String> = emptyList(), val access: Access? = null, val limits: String = "") {
    Notifications("Notifications", "Show them on the PC, answer and clear them there", "To show your notifications on your PC, Shelf has to read them.", access = Access.Notes,
        limits = "Since Android 15 one-time codes are hidden from apps like this one."),
    Texts("Messages", "Read and send texts from the PC", "To show your conversations on your PC and send texts from there, Shelf needs your messages, and your contacts for the names.",
        listOf(P.READ_SMS, P.SEND_SMS, P.READ_CONTACTS), limits = "RCS chats are not open to other apps, so the list isn't complete. Group messages can be read but not sent."),
    Files("Files", "Send and receive files and pictures", "Shelf asks you with a notification before anything is received.", listOf(P.POST_NOTIFICATIONS)),
    Clipboard("Clipboard", "What you copy on the PC can be pasted here", "What you copy on the PC goes onto this phone's clipboard.",
        limits = "Android doesn't let apps read the clipboard in the background. Send it from here, from the share sheet or with the tile in Quick Settings."),
    Pages("Web pages", "Open a page here that is open on the PC", "A page from the PC arrives as a notification.", listOf(P.POST_NOTIFICATIONS)),
    Ring("Find this phone", "Let the PC ring it, even when it is silent", "While it rings, a notification lets you stop it.", listOf(P.POST_NOTIFICATIONS)),
    Media("Now Playing", "See on the PC what plays here, and control it there", "To see what plays on this phone, Shelf needs access to notifications. Android has no separate one for players.", listOf(P.POST_NOTIFICATIONS), Access.Notes),
    Calls("Calls", "See who is calling; silence, decline or answer", "To say who is calling, Shelf needs to know about calls, their number and your contacts.",
        listOf(P.READ_PHONE_STATE, P.READ_CALL_LOG, P.ANSWER_PHONE_CALLS, P.READ_CONTACTS), limits = "The voices stay on the phone, or on its headset."),
    Screen("Screen", "Show this phone's screen on the PC", "The PC can ask for the screen. Android then asks you here, every time.", listOf(P.POST_NOTIFICATIONS), limits = "Android ends it when the phone is locked. Passwords and some apps stay black."),
    Control("Control from the PC", "Touch and type while the screen is shown", "This lets the PC touch everything on this phone, but only while its screen is shown there. Leave it off if you don't need it.", access = Access.Control),
    Camera("Camera", "Use this phone as the PC's camera, and scan documents", "The PC can ask for the camera. You start it here, every time.", listOf(P.CAMERA, P.POST_NOTIFICATIONS)),
    Focus("Focus", "Do Not Disturb the same on both", "To turn Do Not Disturb on and off together with the PC, Shelf needs access to it.", access = Access.Focus);

    fun missing(c: Context): List<String> = asks.filter { c.checkSelfPermission(it) != PackageManager.PERMISSION_GRANTED }

    fun hasAccess(c: Context): Boolean = when (access) {
        null -> true
        Access.Notes -> c.getSystemService(NotificationManager::class.java).isNotificationListenerAccessGranted(ComponentName(c, NoteListener::class.java))
        Access.Focus -> c.getSystemService(NotificationManager::class.java).isNotificationPolicyAccessGranted
        Access.Control -> System.Secure.getString(c.contentResolver, System.Secure.ENABLED_ACCESSIBILITY_SERVICES).orEmpty().split(':')
            .any { ComponentName.unflattenFromString(it) == ComponentName(c, "org.shelf.phone.ControlService") }
    }

    /** Messages also work without contacts, and calls without the number */
    fun ready(c: Context): Boolean = hasAccess(c) && missing(c).none { it in needed() }
    private fun needed() = when (this) {
        Texts -> listOf(P.READ_SMS)
        Calls -> listOf(P.READ_PHONE_STATE)
        Camera -> listOf(P.CAMERA)
        Files, Pages, Ring, Media, Screen -> listOf(P.POST_NOTIFICATIONS)
        else -> emptyList()
    }

    fun accessPage(c: Context): Intent? = when (access) {
        null -> null
        Access.Notes -> Intent(System.ACTION_NOTIFICATION_LISTENER_DETAIL_SETTINGS).putExtra(System.EXTRA_NOTIFICATION_LISTENER_COMPONENT_NAME, ComponentName(c, NoteListener::class.java).flattenToString())
        Access.Focus -> Intent(System.ACTION_NOTIFICATION_POLICY_ACCESS_SETTINGS)
        Access.Control -> Intent(System.ACTION_ACCESSIBILITY_SETTINGS)
    }
}
