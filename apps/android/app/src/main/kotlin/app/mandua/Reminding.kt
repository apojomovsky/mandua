package app.mandua

import android.Manifest
import android.annotation.SuppressLint
import android.app.AlarmManager
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import androidx.core.app.NotificationChannelCompat
import androidx.core.app.NotificationCompat
import androidx.core.app.NotificationManagerCompat
import app.mandua.core.Reminder
import app.mandua.core.ReminderCheck
import app.mandua.core.tr
import kotlinx.coroutines.MainScope
import kotlinx.coroutines.launch

/** Notifications of tasks, and the alarm for the next one. */
class Reminding(private val context: Context) {
    private val notifications = NotificationManagerCompat.from(context)
    private val alarms = context.getSystemService(AlarmManager::class.java)

    /** Whether Android shows them. */
    val allowed
        get() = notifications.areNotificationsEnabled()

    /** Whether Android lets them come on the minute. */
    val exact
        get() = Build.VERSION.SDK_INT < Build.VERSION_CODES.S || alarms.canScheduleExactAlarms()

    fun apply(check: ReminderCheck) {
        for (tag in check.remove) notifications.cancel(tag, ID)
        if (check.show.isNotEmpty()) {
            // Its name follows the language.
            notifications.createNotificationChannel(
                NotificationChannelCompat.Builder(
                        CHANNEL,
                        NotificationManagerCompat.IMPORTANCE_HIGH,
                    )
                    .setName(tr("Reminders"))
                    .build()
            )
        }
        for (one in check.show) show(one)
        val alarm = answer(ALARM, "")
        when {
            check.next == 0L -> alarms.cancel(alarm)
            exact -> setExactly(check.next, alarm)
            else -> alarms.setAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, check.next, alarm)
        }
    }

    // The permission may go away at any time.
    @SuppressLint("MissingPermission")
    private fun setExactly(at: Long, alarm: PendingIntent) =
        try {
            alarms.setExactAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, at, alarm)
        } catch (_: SecurityException) {
            alarms.setAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, at, alarm)
        }

    fun remove(tag: String) = notifications.cancel(tag, ID)

    /** Says that a task could not be ticked, as it is not as it was. A tap leads to it. */
    fun tellChanged(tag: String) =
        send(
            tag,
            builder()
                .setContentTitle(tr("That task changed"))
                .setContentText(tr("Nothing was ticked. Tap to see it."))
                .setContentIntent(opening(tag))
                .setAutoCancel(true),
        )

    private fun send(tag: String, notification: NotificationCompat.Builder) {
        if (
            Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU &&
                context.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) !=
                    PackageManager.PERMISSION_GRANTED
        ) {
            return
        }
        notifications.notify(tag, ID, notification.build())
    }

    private fun show(one: Reminder) {
        // With the phone locked, unless its settings say to show everything.
        val outside = builder().setContentTitle(tr("A task is due")).build()
        val notification =
            builder()
                .setContentTitle(one.title)
                .setContentText(one.body)
                .setContentIntent(opening(one.tag))
                .setAutoCancel(true)
                .setVisibility(NotificationCompat.VISIBILITY_PRIVATE)
                .setPublicVersion(outside)
        if (one.alone) {
            notification
                .addAction(0, tr("Done"), answer(DONE, one.tag))
                .addAction(0, tr("In an hour"), answer(LATER, one.tag))
        }
        send(one.tag, notification)
    }

    private fun builder() =
        NotificationCompat.Builder(context, CHANNEL)
            .setSmallIcon(R.drawable.icon_tasks)
            .setCategory(NotificationCompat.CATEGORY_REMINDER)
            .setPriority(NotificationCompat.PRIORITY_HIGH)

    // Each has its own number, as Android takes those that differ in extras alone as the same.
    private fun answer(action: String, tag: String): PendingIntent =
        PendingIntent.getBroadcast(
            context,
            tag.toIntOrNull() ?: 0,
            Intent(context, ReminderReceiver::class.java).setAction(action).putExtra(TAG, tag),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
        )

    private fun opening(tag: String): PendingIntent =
        PendingIntent.getActivity(
            context,
            tag.toIntOrNull() ?: 0,
            Intent(context, MainActivity::class.java)
                .setAction(Intent.ACTION_VIEW)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                .putExtra(TAG, tag),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
        )

    companion object {
        const val TAG = "app.mandua.reminder"
        const val ALARM = "app.mandua.ALARM"
        const val DONE = "app.mandua.DONE"
        const val LATER = "app.mandua.LATER"
        private const val CHANNEL = "reminders"
        private const val ID = 1
    }
}

/**
 * Hears the alarm and the buttons of notifications, and also when the phone starts, its clock
 * changes or the app is updated, as alarms do not outlive that.
 */
class ReminderReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        val application = context.applicationContext as MainApplication
        val tag = intent.getStringExtra(Reminding.TAG).orEmpty()
        val pending = goAsync()
        MainScope().launch {
            try {
                var changed = false
                when (intent.action) {
                    Reminding.DONE -> {
                        application.reminding.remove(tag)
                        changed = !application.model.remindDone(tag)
                    }
                    Reminding.LATER -> {
                        application.reminding.remove(tag)
                        application.model.remindLater(tag)
                    }
                }
                application.model.remind()
                if (changed) application.reminding.tellChanged(tag)
            } finally {
                pending.finish()
            }
        }
    }
}
