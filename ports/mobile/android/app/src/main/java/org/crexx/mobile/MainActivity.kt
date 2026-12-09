// cREXX License (MIT)
package org.crexx.mobile

import android.net.Uri
import android.os.Bundle
import android.provider.OpenableColumns
import android.util.Log
import android.view.HapticFeedbackConstants
import android.view.KeyEvent
import androidx.activity.ComponentActivity
import androidx.activity.SystemBarStyle
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.viewModels
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.calculateZoom
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.defaultMinSize
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.pointer.positionChange
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import androidx.lifecycle.lifecycleScope

/**
 * Single-activity terminal for the rxlean mobile host: a top bar (OSC title,
 * state, Run/Restart, Stop, Open .rxbin), the ANSI console canvas and an
 * accessory key bar above the soft keyboard. The embedded showcase starts
 * automatically once the console has been measured.
 */
class MainActivity : ComponentActivity() {

    private val vm: TerminalViewModel by viewModels()
    private lateinit var inputView: TerminalInputView

    private val pickModules = registerForActivityResult(ActivityResultContracts.OpenMultipleDocuments()) { uris ->
        if (uris.isNotEmpty()) loadModules(uris)
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        enableEdgeToEdge(
            statusBarStyle = SystemBarStyle.dark(android.graphics.Color.TRANSPARENT),
            navigationBarStyle = SystemBarStyle.dark(android.graphics.Color.TRANSPARENT),
        )
        super.onCreate(savedInstanceState)
        inputView = TerminalInputView(this).apply {
            onText = { vm.sendText(it) }
            onKey = { vm.sendKey(it) }
        }
        setContent {
            MaterialTheme(colorScheme = darkColorScheme()) {
                TerminalScreen(
                    vm = vm,
                    inputView = inputView,
                    onOpen = { pickModules.launch(arrayOf("*/*")) },
                )
            }
        }
    }

    /** Reads picked RXBIN images off the UI thread, then restarts with them. */
    private fun loadModules(uris: List<Uri>) {
        lifecycleScope.launch {
            val images = withContext(Dispatchers.IO) {
                uris.mapNotNull { uri ->
                    runCatching { contentResolver.openInputStream(uri)?.use { it.readBytes() } }
                        .onFailure { Log.e(TAG, "cannot read $uri", it) }
                        .getOrNull()
                }
            }
            if (images.size == uris.size) {
                vm.loadModules(images, displayName(uris.first()).substringBeforeLast('.'))
            }
        }
    }

    private fun displayName(uri: Uri): String {
        contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
            if (c.moveToFirst()) return c.getString(0) ?: "program"
        }
        return uri.lastPathSegment ?: "program"
    }

    /**
     * Hardware keyboards, `adb shell input` and IME key events all pass through
     * here; terminal keys are routed to the VM instead of the view hierarchy.
     */
    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        if (isSystemKey(event.keyCode)) return super.dispatchKeyEvent(event)
        val mods = (if (event.isShiftPressed) MobileVmBridge.MOD_SHIFT else 0) or
            (if (event.isAltPressed) MobileVmBridge.MOD_ALT else 0) or
            (if (event.isCtrlPressed) MobileVmBridge.MOD_CTRL else 0)
        val name = keyName(event.keyCode)
        when (event.action) {
            KeyEvent.ACTION_DOWN -> {
                if (event.isCtrlPressed && event.keyCode == KeyEvent.KEYCODE_C) {
                    vm.interrupt()
                    return true
                }
                if (name != null) {
                    vm.sendKey(name, mods)
                    return true
                }
                val ch = event.getUnicodeChar(event.metaState and KeyEvent.META_CTRL_MASK.inv())
                if (ch > 0 && (ch and KeyCharacterMapCombining) == 0) {
                    vm.sendText(String(Character.toChars(ch)))
                    return true
                }
            }
            KeyEvent.ACTION_MULTIPLE -> {
                val chars = event.characters
                if (event.keyCode == KeyEvent.KEYCODE_UNKNOWN && !chars.isNullOrEmpty()) {
                    vm.sendText(chars)
                    return true
                }
            }
            KeyEvent.ACTION_UP -> {
                if (name != null || event.unicodeChar > 0) return true
            }
        }
        return super.dispatchKeyEvent(event)
    }

    private fun isSystemKey(code: Int) = when (code) {
        KeyEvent.KEYCODE_BACK, KeyEvent.KEYCODE_HOME, KeyEvent.KEYCODE_APP_SWITCH,
        KeyEvent.KEYCODE_VOLUME_UP, KeyEvent.KEYCODE_VOLUME_DOWN, KeyEvent.KEYCODE_VOLUME_MUTE,
        KeyEvent.KEYCODE_POWER, KeyEvent.KEYCODE_MENU -> true
        else -> false
    }

    companion object {
        private const val TAG = "crexx-mobile"
        private const val KeyCharacterMapCombining = 0x80000000.toInt()

        /** Android key code -> host named key (crexx_mobile_host_send_key). */
        fun keyName(code: Int): String? = when (code) {
            KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_NUMPAD_ENTER -> "Enter"
            KeyEvent.KEYCODE_ESCAPE -> "Escape"
            KeyEvent.KEYCODE_TAB -> "Tab"
            KeyEvent.KEYCODE_DEL -> "Backspace"
            KeyEvent.KEYCODE_FORWARD_DEL -> "Delete"
            KeyEvent.KEYCODE_INSERT -> "Insert"
            KeyEvent.KEYCODE_DPAD_UP -> "Up"
            KeyEvent.KEYCODE_DPAD_DOWN -> "Down"
            KeyEvent.KEYCODE_DPAD_LEFT -> "Left"
            KeyEvent.KEYCODE_DPAD_RIGHT -> "Right"
            KeyEvent.KEYCODE_MOVE_HOME -> "Home"
            KeyEvent.KEYCODE_MOVE_END -> "End"
            KeyEvent.KEYCODE_PAGE_UP -> "PageUp"
            KeyEvent.KEYCODE_PAGE_DOWN -> "PageDown"
            in KeyEvent.KEYCODE_F1..KeyEvent.KEYCODE_F12 -> "F${code - KeyEvent.KEYCODE_F1 + 1}"
            else -> null
        }
    }
}

private val BarColor = Color(0xFF1B1D24)
private val BarText = Color(0xFFE6E6E6)
private val BarDim = Color(0xFF9AA0AA)

@Composable
private fun TerminalScreen(vm: TerminalViewModel, inputView: TerminalInputView, onOpen: () -> Unit) {
    val density = LocalDensity.current
    val view = LocalView.current
    val metrics = remember(vm.fontSizeSp, density) {
        CellMetrics(with(density) { vm.fontSizeSp.sp.toPx() })
    }
    var consoleSize by remember { mutableStateOf(IntSize.Zero) }
    var lastBell by remember { mutableIntStateOf(vm.bellCount) }

    // Poll the host once per frame; snapshots happen only on generation change.
    LaunchedEffect(vm) {
        while (isActive) {
            withFrameNanos { }
            vm.poll()
        }
    }
    // Grid size from the console area and font metrics; start after layout.
    LaunchedEffect(consoleSize, metrics) {
        if (consoleSize.width > 0 && consoleSize.height > 0) {
            vm.resize(metrics.columnsFor(consoleSize.width.toFloat()), metrics.rowsFor(consoleSize.height.toFloat()))
            vm.autoStart()
        }
    }
    LaunchedEffect(vm.bellCount) {
        if (vm.bellCount != lastBell) {
            view.performHapticFeedback(HapticFeedbackConstants.LONG_PRESS)
            lastBell = vm.bellCount
        }
    }

    val terminalBg = Color(rgbaToArgb(vm.frame.defaultBg))
    Column(
        Modifier
            .fillMaxSize()
            .background(BarColor)
            .safeDrawingPadding()
    ) {
        TopBar(vm, onOpen)
        if (vm.errorText.isNotEmpty()) {
            Text(
                vm.errorText, color = Color(0xFFFF8A80), fontSize = 12.sp, maxLines = 3,
                modifier = Modifier.fillMaxWidth().padding(horizontal = 8.dp, vertical = 2.dp),
            )
        }
        Box(
            Modifier
                .weight(1f)
                .fillMaxWidth()
                .background(terminalBg)
                .padding(horizontal = 2.dp)
        ) {
            Box(
                Modifier
                    .fillMaxSize()
                    .onSizeChanged { consoleSize = it }
                    .pointerInput(metrics) {
                        terminalGestures(
                            metrics = metrics,
                            onTap = { pos ->
                                val col = (pos.x / metrics.cellWidth).toInt()
                                val row = (pos.y / metrics.cellHeight).toInt()
                                if (col in 0 until vm.frame.cols && row in 0 until vm.frame.rows) vm.sendTap(col, row)
                                // Line mode needs typing; in console mode a tap is
                                // a touch event, the keyboard key toggles the IME.
                                if (!vm.consoleOpen && vm.state == MobileVmBridge.STATE_RUNNING) inputView.showKeyboard()
                                else inputView.requestFocus()
                            },
                            onWheel = { pos, dy ->
                                vm.sendWheel((pos.x / metrics.cellWidth).toInt(), (pos.y / metrics.cellHeight).toInt(), dy)
                            },
                            onZoom = { zoom ->
                                vm.fontSizeSp = (vm.fontSizeSp * zoom)
                                    .coerceIn(TerminalViewModel.MIN_FONT_SP, TerminalViewModel.MAX_FONT_SP)
                            },
                        )
                    }
            ) {
                AnsiConsoleView(vm.frame, vm.frameVersion, metrics, Modifier.fillMaxSize())
                AndroidView(factory = { inputView }, modifier = Modifier.size(1.dp).alpha(0f))
            }
        }
        AccessoryBar(vm, inputView)
    }
}

/**
 * One gesture recogniser for tap, vertical drag (wheel in cell units; drag
 * down reveals older lines) and two-finger pinch (font zoom).
 */
private suspend fun androidx.compose.ui.input.pointer.PointerInputScope.terminalGestures(
    metrics: CellMetrics,
    onTap: (Offset) -> Unit,
    onWheel: (Offset, Int) -> Unit,
    onZoom: (Float) -> Unit,
) {
    val slop = viewConfiguration.touchSlop
    awaitEachGesture {
        val down = awaitFirstDown(requireUnconsumed = false)
        var mode = 0 // 0 undecided, 1 drag, 2 pinch
        var travelled = Offset.Zero
        var pending = 0f
        do {
            val event = awaitPointerEvent()
            val pressed = event.changes.count { it.pressed }
            if (pressed >= 2) {
                mode = 2
                val zoom = event.calculateZoom()
                if (zoom != 1f) onZoom(zoom)
                event.changes.forEach { it.consume() }
            } else if (mode != 2) {
                val change = event.changes.firstOrNull { it.id == down.id } ?: event.changes.first()
                val delta = change.positionChange()
                travelled += delta
                if (mode == 0 && travelled.getDistance() > slop) mode = 1
                if (mode == 1) {
                    pending += delta.y
                    val cells = (pending / metrics.cellHeight).toInt()
                    if (cells != 0) {
                        onWheel(change.position, -cells)
                        pending -= cells * metrics.cellHeight
                    }
                    change.consume()
                }
            }
        } while (event.changes.any { it.pressed })
        if (mode == 0) onTap(down.position)
    }
}

@Composable
private fun TopBar(vm: TerminalViewModel, onOpen: () -> Unit) {
    val running = vm.state == MobileVmBridge.STATE_RUNNING
    Row(
        Modifier.fillMaxWidth().height(52.dp).padding(start = 12.dp, end = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Column(Modifier.weight(1f)) {
            Text(
                vm.title.ifEmpty { "cREXX Mobile" }, color = BarText, fontSize = 15.sp,
                fontWeight = FontWeight.SemiBold, maxLines = 1, overflow = TextOverflow.Ellipsis,
            )
            val status = buildString {
                append(MobileVmBridge.stateName(vm.state))
                if (vm.state == MobileVmBridge.STATE_FINISHED) append(" rc=").append(vm.exitCode)
                if (vm.consoleOpen) append(" · console")
                append(" · ").append(vm.frame.cols).append('×').append(vm.frame.rows)
                if (vm.viewOffset > 0) append(" · ↑").append(vm.viewOffset)
                append(" · ").append(vm.programName)
            }
            Text(status, color = BarDim, fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
        BarButton(if (running) "Restart" else "Run") { vm.restart() }
        BarButton("Stop", enabled = running) { vm.stop() }
        BarButton("Open") { onOpen() }
        if (vm.programName != TerminalViewModel.DEMO_NAME) BarButton("Demo") { vm.useDemo() }
    }
}

@Composable
private fun BarButton(label: String, enabled: Boolean = true, onClick: () -> Unit) {
    TextButton(
        onClick = onClick, enabled = enabled,
        contentPadding = PaddingValues(horizontal = 8.dp, vertical = 0.dp),
        modifier = Modifier.defaultMinSize(minWidth = 40.dp),
    ) { Text(label, fontSize = 13.sp) }
}

/** Keys a phone keyboard lacks; horizontally scrollable above the IME. */
@Composable
private fun AccessoryBar(vm: TerminalViewModel, inputView: TerminalInputView) {
    val keys = listOf(
        "⌨" to { inputView.toggleKeyboard() },
        "Esc" to { vm.sendKey("Escape") },
        "Tab" to { vm.sendKey("Tab") },
        "^C" to { vm.interrupt() },
        "←" to { vm.sendKey("Left") },
        "↑" to { vm.sendKey("Up") },
        "↓" to { vm.sendKey("Down") },
        "→" to { vm.sendKey("Right") },
        "Home" to { vm.sendKey("Home") },
        "End" to { vm.sendKey("End") },
        "PgUp" to { vm.sendKey("PageUp") },
        "PgDn" to { vm.sendKey("PageDown") },
        "⏎" to { vm.sendKey("Enter") },
    )
    Row(
        Modifier
            .fillMaxWidth()
            .background(BarColor)
            .horizontalScroll(rememberScrollState())
            .padding(horizontal = 4.dp, vertical = 4.dp),
        horizontalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        keys.forEach { (label, action) ->
            Box(
                Modifier
                    .clip(RoundedCornerShape(6.dp))
                    .background(Color(0xFF2C2F38))
                    .clickable { action() }
                    .defaultMinSize(minWidth = 44.dp, minHeight = 36.dp)
                    .padding(horizontal = 10.dp),
                contentAlignment = Alignment.Center,
            ) {
                Text(label, color = BarText, fontSize = 14.sp, fontFamily = FontFamily.Monospace)
            }
        }
    }
}
