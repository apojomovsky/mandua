package app.mandua.ui

import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import app.mandua.Command
import app.mandua.R
import app.mandua.core.tr

/** What a new phone begins with: where notes are, and what to do. None of it has to be chosen. */
@Composable
fun Welcome(actions: Actions) {
    val colours = LocalColours.current
    Column(
        Modifier.fillMaxWidth()
            .padding(horizontal = 16.dp, vertical = 8.dp)
            .clip(MaterialTheme.shapes.large)
            .background(colours.raised.shown)
            .padding(20.dp)
            .testTag("welcome")
    ) {
        val light = actions.model.settings.collectAsState().value.light
        Image(
            painterResource(if (light) R.drawable.logo_light else R.drawable.logo_dark),
            null,
            Modifier.width(120.dp).padding(bottom = 12.dp).testTag("welcomeLogo"),
        )
        Text(
            tr("Your notes and tasks live with you"),
            Modifier.semantics { heading() },
            style = MaterialTheme.typography.titleMedium,
            color = colours.bright.shown,
        )
        Text(
            tr(
                "There is no account, and nothing is sent to us. If you lose this phone or remove the app, what is only here is lost."
            ),
            Modifier.padding(top = 6.dp),
            style = MaterialTheme.typography.bodyMedium,
        )
        Column(
            Modifier.fillMaxWidth().padding(vertical = 16.dp),
            horizontalAlignment = Alignment.CenterHorizontally,
        ) {
            val shape = RoundedCornerShape(16.dp)
            Box(
                Modifier.size(56.dp)
                    .clip(shape)
                    .background(colours.surface.shown)
                    .border(2.dp, MaterialTheme.colorScheme.primary, shape),
                contentAlignment = Alignment.Center,
            ) {
                Sign(R.drawable.icon_phone, Modifier.size(28.dp), colours.bright.shown)
            }
            Text(
                tr("This phone"),
                Modifier.padding(top = 8.dp),
                style = MaterialTheme.typography.labelLarge,
                color = colours.bright.shown,
            )
            Text(
                tr("Everything is here"),
                style = MaterialTheme.typography.bodySmall,
                color = colours.muted.shown,
            )
        }
        Button({ actions.model.startHere() }, Modifier.fillMaxWidth()) { Text(tr("Start Here")) }
        OutlinedButton(
            { actions.run(Command.ConnectComputer) },
            Modifier.fillMaxWidth().padding(top = 8.dp),
        ) {
            Text(Command.ConnectComputer.title.removeSuffix("..."))
        }
        TextButton({ actions.run(Command.SetUpSync) }, Modifier.fillMaxWidth()) {
            Text(tr("I already use Mandu'a somewhere else..."))
        }
    }
}
