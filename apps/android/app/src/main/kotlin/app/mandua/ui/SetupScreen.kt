package app.mandua.ui

import android.view.WindowManager
import androidx.activity.compose.LocalActivity
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.text.input.KeyboardActionHandler
import androidx.compose.foundation.text.input.TextFieldLineLimits
import androidx.compose.foundation.text.input.TextFieldState
import androidx.compose.foundation.text.input.TextObfuscationMode
import androidx.compose.foundation.text.input.clearText
import androidx.compose.foundation.text.input.setTextAndPlaceCursorAtEnd
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.Checkbox
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedSecureTextField
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import app.mandua.R
import app.mandua.core.AwayState
import app.mandua.core.Device
import app.mandua.core.DevicesState
import app.mandua.core.Form
import app.mandua.core.Invitation
import app.mandua.core.Language
import app.mandua.core.SetupState
import app.mandua.core.Sketch
import app.mandua.core.tr
import java.io.File

/** While it is there the screen is left out of pictures and of the list of recent apps. */
@Composable
fun Private() {
    val window = LocalActivity.current?.window ?: return
    DisposableEffect(window) {
        window.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
        onDispose { window.clearFlags(WindowManager.LayoutParams.FLAG_SECURE) }
    }
}

/** The recovery sheet is ready: asks where to. */
@Composable
private fun SheetDialog(file: File, actions: Actions) {
    fun close() {
        actions.sheet = null
    }
    AlertDialog(
        onDismissRequest = ::close,
        title = { Text(file.name) },
        text = { Text(tr("Print it and keep it on paper. Then delete the file.")) },
        confirmButton = {
            TextButton({
                close()
                actions.share(file)
            }) {
                Text(tr("Share"))
            }
        },
        dismissButton = {
            TextButton({
                close()
                actions.store(file)
            }) {
                Text(tr("Save"))
            }
        },
    )
}

/** What each step shows. */
private fun sketchOf(state: SetupState) =
    when (state.step) {
        "server" -> Sketch.CodeFromComputer
        "scan" -> if (state.again) Sketch.PhoneApart else Sketch.PhoneReadsCode
        "confirm",
        "taken" -> Sketch.PhoneReadsCode
        "send" -> Sketch.PhoneSendsNotes
        "number" -> Sketch.NumberFromPhone
        "unlock",
        "create" -> Sketch.Locked
        "recovery" -> Sketch.RecoverySheet
        else -> Sketch.PhoneJoined
    }

/** Connects the notes to a server, step by step. */
@Composable
fun SetupScreen(actions: Actions) {
    val model = actions.model
    val setup by model.setup.collectAsState()
    val sync by model.sync.collectAsState()
    val state = setup ?: return
    // Whether an address was typed as the code, which then asks for a token.
    var advanced by remember { mutableStateOf(false) }
    var typing by remember { mutableStateOf(false) }
    // Not kept by Android for later, as they are secrets.
    val code = remember { TextFieldState() }
    val typed = remember { TextFieldState() }
    val url = remember { TextFieldState() }
    val token = remember { TextFieldState() }
    var allowHttp by remember { mutableStateOf(false) }
    val secret = remember { TextFieldState() }
    val passphrase = remember { TextFieldState() }
    // The user has the recovery key in one of these ways.
    val keyShown = remember { mutableStateOf(false) }
    val sheetMade = remember { mutableStateOf(false) }
    LaunchedEffect(actions.sheet) { if (actions.sheet != null) sheetMade.value = true }
    Private()

    val ready =
        when (state.step) {
            "server" ->
                if (advanced) url.text.isNotBlank() && token.text.isNotBlank()
                else code.text.isNotBlank()
            "scan" -> !typing || typed.text.isNotBlank()
            "unlock" -> secret.text.isNotEmpty()
            "create" -> passphrase.text.isNotEmpty()
            "recovery" -> keyShown.value || sheetMade.value
            else -> true
        } && !state.busy
    fun TextFieldState.told() = text.toString()
    fun next() {
        if (!ready) return
        when (state.step) {
            "server" ->
                actions.askForHome {
                    if (advanced) {
                        model.continueSetup {
                            connect(url.told().trim(), token.told().trim(), allowHttp)
                        }
                    } else {
                        model.continueSetup { join(code.told()) }
                    }
                }
            "scan" -> {
                val told = typed.told().trim()
                // Any code goes here, and it is known by how it begins.
                if (!typing) {
                    typing = true
                } else if ("mandua://" in told) {
                    actions.askForHome { model.beginSetup(told) }
                } else if (told.startsWith("http") && "/connect#" !in told) {
                    advanced = true
                    url.setTextAndPlaceCursorAtEnd(told)
                    model.beginSetup()
                } else {
                    model.continueSetup { takeCode(told) }
                }
            }
            "taken" -> model.continueSetup { confirmComputer() }
            "confirm",
            "send" -> actions.askForHome { model.continueSetup { confirmComputer() } }
            "unlock" -> model.continueSetup { unlock(secret.told()) }
            "create" -> model.continueSetup { createVault(passphrase.told()) }
            "recovery" -> model.continueSetup { confirmSaved() }
            "away" -> {}
            else -> actions.back()
        }
    }

    actions.sheet?.let { SheetDialog(it, actions) }
    Column(Modifier.fillMaxSize()) {
        Bar(tr("Devices"), actions::back)
        Column(
            Modifier.weight(1f).verticalScroll(rememberScrollState()).padding(horizontal = 24.dp)
        ) {
            SketchPicture(sketchOf(state), Modifier.padding(vertical = 8.dp))
            Text(
                state.title,
                Modifier.padding(vertical = 8.dp).semantics { heading() },
                style = MaterialTheme.typography.headlineSmall,
                color = LocalColours.current.bright.shown,
            )
            Text(state.explanation, style = MaterialTheme.typography.bodyMedium)
            Gap(20)
            when (state.step) {
                "server" ->
                    if (advanced) {
                        Field(tr("Address"), url, !state.busy, secret = false)
                        Field(tr("Access token"), token, !state.busy, onDone = ::next)
                        Check(tr("Allow unencrypted HTTP (trusted networks only)"), allowHttp) {
                            allowHttp = it
                        }
                    } else {
                        Field(tr("Code"), code, !state.busy, onDone = ::next)
                    }
                "scan" ->
                    if (typing || state.error.isNotEmpty()) {
                        typing = true
                        Field(tr("Code"), typed, !state.busy, secret = false, onDone = ::next)
                    }
                "confirm",
                "send",
                "taken" -> {}
                "number" ->
                    Text(
                        state.number,
                        Modifier.fillMaxWidth().testTag("number"),
                        style =
                            MaterialTheme.typography.displayLarge.copy(
                                fontFamily = LocalFonts.current.code
                            ),
                        color = LocalColours.current.bright.shown,
                        textAlign = TextAlign.Center,
                    )
                "unlock" ->
                    Field(
                        tr("Passphrase or recovery key"),
                        secret,
                        !state.busy,
                        onDone = ::next,
                    )
                // It is seen, as it is chosen now and typed only once.
                "create" ->
                    Field(tr("Passphrase"), passphrase, !state.busy, seen = true, onDone = ::next)
                "recovery" -> {
                    if (keyShown.value) {
                        SelectionContainer {
                            Text(
                                state.recoveryKey,
                                Modifier.testTag("recovery"),
                                style =
                                    MaterialTheme.typography.bodyLarge.copy(
                                        fontFamily = LocalFonts.current.code
                                    ),
                            )
                        }
                        TextButton({ actions.copy(state.recoveryKey, secret = true) }) {
                            Text(tr("Copy"))
                        }
                    } else {
                        Button({ actions.saveSheet() }) { Text(tr("Save the Sheet...")) }
                        TextButton({ keyShown.value = true }) { Text(tr("Show the Key Instead")) }
                    }
                }
                "away" ->
                    AwayButtons(actions, !state.busy) { relay ->
                        model.continueSetup { chooseInSetup(relay) }
                    }
                else ->
                    Text(
                        listOf(sync.told, sync.progress)
                            .filter(String::isNotEmpty)
                            .joinToString(" "),
                        color =
                            if (sync.state == "failed") MaterialTheme.colorScheme.error
                            else MaterialTheme.colorScheme.onSurfaceVariant,
                    )
            }
            Gap(8)
            if (state.busy) {
                Text(
                    if (state.step == "number") tr("Waiting for the number\u2026")
                    else tr("Contacting your device\u2026"),
                    style = MaterialTheme.typography.bodyMedium,
                )
                LinearProgressIndicator(Modifier.fillMaxWidth().padding(top = 12.dp))
            } else if (state.error.isNotEmpty()) {
                Text(
                    state.error,
                    Modifier.testTag("error"),
                    color = MaterialTheme.colorScheme.error,
                    style = MaterialTheme.typography.bodyMedium,
                )
                if (!actions.reachesHome) HomeBlocked(actions)
            }
        }
        Row(
            Modifier.fillMaxWidth().padding(24.dp, 12.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            if (state.step == "taken") {
                TextButton({ next() }) { Text(tr("Use This Computer")) }
            } else if (state.mayReturn) {
                TextButton(
                    {
                        secret.clearText()
                        // Any code goes in the other form.
                        if (state.step == "unlock") model.beginComputer()
                        else model.continueSetup { returnToCode() }
                    },
                    enabled = !state.busy,
                ) {
                    Text(if (state.step == "unlock") tr("I Have a Code") else tr("Back"))
                }
            }
            Spacer(Modifier.weight(1f))
            // That page has an answer in each button.
            if (state.step == "scan" && !typing) {
                // What is advised is the camera.
                OutlinedButton(::next, enabled = ready) { Text(tr("I Have a Code")) }
            } else if (state.step != "away" && state.step != "number")
                Button(
                    { if (state.step == "taken") actions.back() else next() },
                    enabled = ready,
                ) {
                    Text(
                        when (state.step) {
                            "unlock" -> tr("Connect")
                            "create" -> tr("Encrypt and Connect")
                            "recovery" -> if (keyShown.value) tr("I Have It") else tr("Continue")
                            "confirm" -> tr("Yes, Connect")
                            "send" -> tr("Send My Notes")
                            "taken" -> tr("Stay as It Is")
                            "done" -> tr("Close")
                            else -> tr("Continue")
                        }
                    )
                }
        }
    }
}

/** The answers on synchronizing away from home. None stands out, as none is advised. */
@Composable
private fun AwayButtons(
    actions: Actions,
    enabled: Boolean,
    onOwn: (() -> Unit)? = null,
    onChoose: (Boolean) -> Unit,
) {
    val wide = Modifier.fillMaxWidth().padding(bottom = 8.dp)
    OutlinedButton({ onChoose(true) }, wide, enabled) { Text(tr("Use a Relay")) }
    OutlinedButton({ onChoose(false) }, wide, enabled) { Text(tr("Only at Home")) }
    if (onOwn != null) {
        OutlinedButton(onOwn, wide, enabled) { Text(tr("My Own Relay...")) }
    }
    TextButton({ actions.places.go(Place.AwayPage) }) { Text(tr("How does this work?")) }
}

/** Changes whether to synchronize away from home too. */
@Composable
fun AwayScreen(actions: Actions) {
    val model = actions.model
    val away by model.away.collectAsState()
    var chosen by remember { mutableStateOf(false) }
    var asking by rememberSaveable { mutableStateOf(false) }
    if (asking) {
        NameDialog(
            tr("Address of your relay"),
            tr("Use It"),
            hint = "https://relay.example.org",
            onDismiss = { asking = false },
        ) {
            chosen = true
            model.useOwnRelay(it)
        }
    }
    DisposableEffect(model) {
        model.beginAway()
        onDispose { model.endAway() }
    }
    val state = away ?: AwayState(busy = true)
    LaunchedEffect(chosen, state) {
        if (chosen && !state.busy && state.error.isEmpty()) actions.back()
    }
    Column(Modifier.fillMaxSize()) {
        Bar(tr("Away from home"), actions::back)
        Column(Modifier.verticalScroll(rememberScrollState()).padding(horizontal = 24.dp)) {
            Text(
                state.question,
                Modifier.padding(vertical = 8.dp).semantics { heading() },
                style = MaterialTheme.typography.headlineSmall,
                color = LocalColours.current.bright.shown,
            )
            Text(state.explanation, style = MaterialTheme.typography.bodyMedium)
            Text(
                if (state.error.isNotEmpty()) state.error else tr("Now: {0}.", state.now),
                Modifier.padding(vertical = 20.dp),
                style = MaterialTheme.typography.bodyMedium,
                color =
                    if (state.error.isNotEmpty()) MaterialTheme.colorScheme.error
                    else MaterialTheme.colorScheme.onSurfaceVariant,
            )
            AwayButtons(actions, state.possible && !state.busy, { asking = true }) { relay ->
                chosen = true
                model.chooseAway(relay)
            }
            if (state.busy) LinearProgressIndicator(Modifier.fillMaxWidth().padding(top = 12.dp))
        }
    }
}

/** How synchronizing away from home works. */
@Composable
fun AwayPageScreen(actions: Actions) {
    val page by produceState("", Language.changes) { value = actions.model.awayPage() }
    Column(Modifier.fillMaxSize()) {
        Bar(tr("Away from home"), actions::back)
        ReadOnly(actions, page)
    }
}

/** Why a server at home may be out of reach, and the way out. */
@Composable
fun HomeBlocked(actions: Actions, modifier: Modifier = Modifier) {
    Column(modifier) {
        Text(
            tr(
                "Android does not let Mandu'a reach devices of your own network. If your always-on device is there, allow access to nearby devices."
            ),
            Modifier.padding(top = 8.dp),
            style = MaterialTheme.typography.bodyMedium,
        )
        TextButton(actions::allowHome) { Text(tr("Allow Access")) }
    }
}

@Composable
private fun Field(
    name: String,
    value: TextFieldState,
    enabled: Boolean,
    secret: Boolean = true,
    seen: Boolean = false,
    onDone: (() -> Unit)? = null,
) {
    val modifier = Modifier.fillMaxWidth().padding(bottom = 12.dp).testTag(name)
    val action = if (onDone == null) ImeAction.Next else ImeAction.Done
    val act = onDone?.let { KeyboardActionHandler { _ -> it() } }
    if (!secret) {
        OutlinedTextField(
            value,
            modifier,
            enabled,
            label = { Text(name) },
            lineLimits = TextFieldLineLimits.SingleLine,
            keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Uri, imeAction = action),
            onKeyboardAction = act,
        )
        return
    }
    var shown by remember { mutableStateOf(seen) }
    OutlinedSecureTextField(
        value,
        modifier,
        enabled,
        label = { Text(name) },
        trailingIcon = {
            TextButton({ shown = !shown }) { Text(if (shown) tr("Hide") else tr("Show")) }
        },
        textObfuscationMode =
            if (shown) TextObfuscationMode.Visible else TextObfuscationMode.RevealLastTyped,
        // So that the keyboard does not learn it.
        keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Password, imeAction = action),
        onKeyboardAction = act,
    )
}

@Composable
private fun Check(name: String, value: Boolean, onChange: (Boolean) -> Unit) {
    Row(
        Modifier.fillMaxWidth()
            .toggleable(value, role = Role.Checkbox, onValueChange = onChange)
            .heightIn(min = 48.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Checkbox(value, null, Modifier.padding(end = 12.dp))
        Text(name, style = MaterialTheme.typography.bodyMedium)
    }
}

/** Makes and shows the code that connects another device. */
@Composable
fun AddDeviceScreen(actions: Actions) {
    val model = actions.model
    val invitation by model.invitation.collectAsState()
    var shown by remember { mutableStateOf(false) }
    DisposableEffect(model) {
        model.invite()
        onDispose { model.endInvitation() }
    }
    Private()
    val state = invitation ?: Invitation()
    Column(Modifier.fillMaxSize()) {
        Bar(tr("Add a Computer"), actions::back)
        Column(Modifier.verticalScroll(rememberScrollState()).padding(horizontal = 24.dp)) {
            Text(
                tr(
                    "On the computer, open Mandu'a, choose Devices, I Have a Code, and paste this one. Then it asks for your passphrase, or the recovery key.\n\nThe code connects one device and lasts a day. Until then it is like a password: send it only to yourself."
                ),
                style = MaterialTheme.typography.bodyMedium,
            )
            Gap(20)
            if (state.code.isEmpty()) {
                Text(
                    if (state.busy) tr("Making a code…") else state.error,
                    style = MaterialTheme.typography.bodyMedium,
                    color =
                        if (state.busy) MaterialTheme.colorScheme.onSurfaceVariant
                        else MaterialTheme.colorScheme.error,
                )
                if (!state.busy) TextButton({ model.invite() }) { Text(tr("Try Again")) }
                return@Column
            }
            Text(
                if (shown) state.code else "mandua://" + "\u2022".repeat(24),
                Modifier.testTag("code"),
                style =
                    MaterialTheme.typography.bodyMedium.copy(fontFamily = LocalFonts.current.code),
            )
            Row {
                TextButton({ shown = !shown }) { Text(if (shown) tr("Hide") else tr("Show")) }
                TextButton({ actions.copy(state.code, secret = true) }) { Text(tr("Copy")) }
            }
        }
    }
}

@Composable
private fun DeviceRow(
    device: Device,
    ready: Boolean,
    free: Boolean,
    onClick: () -> Unit,
    onRemove: () -> Unit,
) =
    Row(
        Modifier.fillMaxWidth()
            .clickable(ready, onClick = onClick)
            .heightIn(min = 68.dp)
            .padding(horizontal = 20.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Icon(
            painterResource(
                when (device.form) {
                    Form.Computer -> R.drawable.icon_computer
                    Form.Phone -> R.drawable.icon_phone
                    Form.Tablet -> R.drawable.icon_tablet
                }
            ),
            // The line below its name says what it is.
            null,
            Modifier.size(24.dp),
            tint =
                if (device.ours) MaterialTheme.colorScheme.primary
                else MaterialTheme.colorScheme.onSurfaceVariant,
        )
        Names(device.name, device.details, Modifier.weight(1f).padding(start = 16.dp))
        if (device.ours) TextButton(onRemove, enabled = free) { Text(tr("Disconnect...")) }
        else TextButton(onRemove, enabled = ready) { Text(tr("Remove...")) }
    }

/** Lists the devices that share the notes, names them and removes them. */
@Composable
fun DevicesScreen(actions: Actions) {
    val model = actions.model
    val devices by model.devices.collectAsState()
    var naming by remember { mutableStateOf<Device?>(null) }
    var removing by remember { mutableStateOf<Device?>(null) }
    var adding by rememberSaveable { mutableStateOf(false) }
    var anyway by remember { mutableStateOf("") }
    DisposableEffect(model) {
        model.beginDevices()
        onDispose { model.endDevices() }
    }
    val state = devices ?: DevicesState(busy = true)
    LaunchedEffect(state.left) {
        if (state.left) {
            model.left()
            actions.back()
        }
    }
    LaunchedEffect(state.cannotLeave) { anyway = state.cannotLeave }
    Column(Modifier.fillMaxSize()) {
        Bar(tr("Devices"), actions::back)
        Column(Modifier.weight(1f).verticalScroll(rememberScrollState())) {
            Text(
                tr("These devices share your notes. Each has a complete copy.") +
                    " " +
                    tr("Tap a device to rename it."),
                Modifier.padding(horizontal = 20.dp, vertical = 8.dp),
                style = MaterialTheme.typography.bodyMedium,
            )
            for (device in state.devices) {
                val ready = state.current && !state.busy
                DeviceRow(device, ready, !state.busy, { naming = device }) { removing = device }
            }
            Text(
                state.note,
                Modifier.padding(horizontal = 20.dp, vertical = 12.dp),
                style = MaterialTheme.typography.bodyMedium,
                color =
                    if (state.wrong) MaterialTheme.colorScheme.error
                    else MaterialTheme.colorScheme.onSurfaceVariant,
            )
            if (state.away.isNotEmpty()) {
                Row(
                    Modifier.fillMaxWidth()
                        .clickable { actions.places.go(Place.Away) }
                        .heightIn(min = 68.dp)
                        .padding(horizontal = 20.dp, vertical = 6.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Names(tr("Away from home"), state.away, Modifier.weight(1f))
                }
            }
        }
        Row(Modifier.fillMaxWidth().padding(horizontal = 20.dp, vertical = 16.dp)) {
            OutlinedButton({ adding = true }, Modifier.weight(1f)) { Text(tr("Add a Phone")) }
            Spacer(Modifier.width(12.dp))
            OutlinedButton({ actions.places.go(Place.AddDevice) }, Modifier.weight(1f)) {
                Text(tr("Add a Computer"))
            }
        }
    }
    if (adding) {
        AlertDialog(
            onDismissRequest = { adding = false },
            title = { Text(tr("Add it from your computer")) },
            text = {
                Text(
                    tr(
                        "There, choose Devices, Add a Phone.\n\nIs that computer gone? On the new one, choose Add a Phone, and take this phone."
                    )
                )
            },
            confirmButton = { TextButton({ adding = false }) { Text(tr("Close")) } },
        )
    }
    if (anyway.isNotEmpty()) {
        ConfirmDialog(anyway, tr("Disconnect Anyway"), onDismiss = { anyway = "" }) {
            model.leaveDevices(anyway = true)
        }
    }
    removing?.let { device ->
        val yes = if (device.ours) tr("Disconnect") else tr("Remove")
        ConfirmDialog(device.removal, yes, onDismiss = { removing = null }) {
            if (device.ours) {
                actions.askForOwner(tr("Disconnect")) { model.leaveDevices(anyway = false) }
                return@ConfirmDialog
            }
            // Whoever finds this phone unlocked cannot remove the others with it.
            actions.askForOwner(tr("Remove {0}", device.name)) { model.removeDevice(device.id) }
        }
    }
    naming?.let { device ->
        NameDialog(
            tr("Name of the device"),
            tr("Rename"),
            device.name,
            onDismiss = { naming = null },
        ) {
            model.renameDevice(device.id, it)
        }
    }
}
