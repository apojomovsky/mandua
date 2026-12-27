package app.mandua

import android.content.Context
import androidx.work.Constraints
import androidx.work.ExistingPeriodicWorkPolicy
import androidx.work.ExistingWorkPolicy
import androidx.work.NetworkType
import androidx.work.OneTimeWorkRequestBuilder
import androidx.work.PeriodicWorkRequestBuilder
import androidx.work.WorkManager
import androidx.work.Worker
import androidx.work.WorkerParameters
import app.mandua.core.CoreException
import app.mandua.core.Notebook
import java.util.concurrent.TimeUnit
import kotlinx.coroutines.runBlocking

/** Synchronizes while no screen of the app is open. */
class SyncWorker(context: Context, parameters: WorkerParameters) : Worker(context, parameters) {
    override fun doWork(): Result {
        val application = applicationContext as MainApplication
        return try {
            Notebook.synchronizeOnce(application.root)
            // Others may have added tasks, or done them.
            runBlocking { application.model.remind() }
            Result.success()
        } catch (_: CoreException) {
            // Usually the server is out of reach; the periodic one tries again anyway.
            if (runAttemptCount < 3) Result.retry() else Result.failure()
        }
    }

    companion object {
        private const val PERIODIC = "periodic"
        private const val LEAVING = "leaving"

        /** Sends what is left as soon as possible, and then looks for news at times. */
        fun enqueue(application: MainApplication) {
            val settings = application.model.settings.value
            val manager = WorkManager.getInstance(application)
            if (!settings.autoSync || !application.model.sync.value.connected) {
                manager.cancelUniqueWork(PERIODIC)
                return
            }
            val network =
                Constraints.Builder().setRequiredNetworkType(NetworkType.CONNECTED).build()
            manager.enqueueUniqueWork(
                LEAVING,
                ExistingWorkPolicy.REPLACE,
                OneTimeWorkRequestBuilder<SyncWorker>()
                    .setConstraints(network)
                    // What was typed last has to be written first.
                    .setInitialDelay(2, TimeUnit.SECONDS)
                    .build(),
            )
            manager.enqueueUniquePeriodicWork(
                PERIODIC,
                ExistingPeriodicWorkPolicy.KEEP,
                PeriodicWorkRequestBuilder<SyncWorker>(15, TimeUnit.MINUTES)
                    .setConstraints(network)
                    .build(),
            )
        }
    }
}
