// cREXX License (MIT)
package org.crexx.mobile

import android.os.SystemClock
import android.util.Log
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.lifecycle.ViewModel

/**
 * Owns the native VM bridge across configuration changes (rotation) and turns
 * its polled state into Compose state. All methods run on the UI thread.
 */
class TerminalViewModel : ViewModel() {

    private var bridge: MobileVmBridge = MobileVmBridge(INITIAL_COLS, INITIAL_ROWS)

    /** Latest snapshot; [frameVersion] changes whenever it is refreshed. */
    val frame = ConsoleFrame()
    var frameVersion by mutableIntStateOf(0)
        private set
    var title by mutableStateOf("")
        private set
    var state by mutableIntStateOf(MobileVmBridge.STATE_IDLE)
        private set
    var exitCode by mutableIntStateOf(0)
        private set
    var errorText by mutableStateOf("")
        private set
    var consoleOpen by mutableStateOf(false)
        private set
    var bellCount by mutableIntStateOf(0)
        private set
    var viewOffset by mutableIntStateOf(0)
        private set
    var programName by mutableStateOf(DEMO_NAME)
        private set

    /** Terminal font size in sp (pinch-to-zoom), kept across rotation. */
    var fontSizeSp by mutableFloatStateOf(DEFAULT_FONT_SP)

    var started = false
        private set

    private val info = IntArray(MobileVmBridge.INFO_LENGTH)
    private var lastGeneration = -1L
    private var gridCols = INITIAL_COLS
    private var gridRows = INITIAL_ROWS

    /** Custom modules from the document picker; empty = embedded showcase. */
    private var modules: List<ByteArray> = emptyList()
    private var restartPending = false
    private var restartRequestedAt = 0L

    val version: String = MobileVmBridge.version

    /** Called every frame: snapshots when the terminal generation changes. */
    fun poll() {
        val b = bridge
        val st = b.state
        val gen = b.generation
        if (gen != lastGeneration || st != state) {
            lastGeneration = gen
            refreshSnapshot(b)
            if (st != MobileVmBridge.STATE_RUNNING) {
                exitCode = b.exitCode
                errorText = if (st == MobileVmBridge.STATE_FAILED) b.error else ""
            }
            state = st
        }
        consoleOpen = b.consoleOpen
        if (restartPending) {
            if (st != MobileVmBridge.STATE_RUNNING) {
                restartPending = false
                launch()
            } else if (SystemClock.uptimeMillis() - restartRequestedAt > STOP_GRACE_MS) {
                // The program did not reach a safe point (e.g. waiting with no
                // output); discard the host and start on a fresh one.
                Log.w(TAG, "program ignored stop request; replacing host")
                restartPending = false
                replaceBridge()
                launch()
            }
        }
    }

    private fun refreshSnapshot(b: MobileVmBridge) {
        var count = b.snapshot(frame.cells, info)
        if (count < 0) {
            val needed = info[MobileVmBridge.INFO_COLS] * info[MobileVmBridge.INFO_ROWS] * 4
            if (needed > frame.cells.size) frame.cells = IntArray(needed)
            count = b.snapshot(frame.cells, info)
        }
        if (count < 0) return
        frame.cols = info[MobileVmBridge.INFO_COLS]
        frame.rows = info[MobileVmBridge.INFO_ROWS]
        frame.cursorCol = info[MobileVmBridge.INFO_CURSOR_COL]
        frame.cursorRow = info[MobileVmBridge.INFO_CURSOR_ROW]
        viewOffset = info[MobileVmBridge.INFO_VIEW_OFFSET]
        frame.cursorVisible = info[MobileVmBridge.INFO_CURSOR_VISIBLE] != 0 && viewOffset == 0
        frame.defaultFg = info[MobileVmBridge.INFO_DEFAULT_FG]
        frame.defaultBg = info[MobileVmBridge.INFO_DEFAULT_BG]
        bellCount = info[MobileVmBridge.INFO_BELL_COUNT]
        title = b.title
        frameVersion++
    }

    /** Applies the grid size derived from the view and font metrics. */
    fun resize(cols: Int, rows: Int) {
        if (cols < 1 || rows < 1) return
        gridCols = cols
        gridRows = rows
        bridge.resize(cols, rows)
    }

    /** Starts the embedded showcase once, after the first layout. */
    fun autoStart() {
        if (!started) launch()
    }

    /** Run (when stopped) or restart (when running) the current program. */
    fun restart() {
        if (state == MobileVmBridge.STATE_RUNNING) {
            bridge.interrupt()
            restartPending = true
            restartRequestedAt = SystemClock.uptimeMillis()
        } else {
            launch()
        }
    }

    /** Replaces the program with picked RXBIN images (loaded in order). */
    fun loadModules(images: List<ByteArray>, name: String) {
        modules = images
        programName = name
        restart()
    }

    /** Back to the embedded showcase. */
    fun useDemo() {
        modules = emptyList()
        programName = DEMO_NAME
        restart()
    }

    fun stop() = bridge.interrupt()

    private fun launch() {
        val b = bridge
        if (b.state != MobileVmBridge.STATE_IDLE && !b.reset()) {
            replaceBridge()
        }
        val target = bridge
        val ok = if (modules.isEmpty()) target.addDemo() else modules.all { target.addModule(it) }
        if (!ok) {
            Log.e(TAG, "failed to add program modules")
        }
        target.resize(gridCols, gridRows)
        if (!target.start(arrayOf(programName))) Log.e(TAG, "start failed: ${target.error}")
        started = true
        lastGeneration = -1L
    }

    private fun replaceBridge() {
        bridge.close(200)
        bridge = MobileVmBridge(gridCols, gridRows)
        lastGeneration = -1L
    }

    // ---- Input ---------------------------------------------------------------
    fun sendKey(name: String, mods: Int = 0) = bridge.sendKey(name, mods)
    fun sendText(text: String) = bridge.sendText(text)
    fun sendPaste(text: String) = bridge.sendPaste(text)
    fun sendTap(col: Int, row: Int) = bridge.sendTap(col, row)
    fun sendWheel(col: Int, row: Int, dy: Int) = bridge.sendWheel(col, row, 0, dy)
    fun interrupt() = bridge.interrupt()

    override fun onCleared() {
        bridge.close(2000)
    }

    companion object {
        private const val TAG = "crexx-mobile"
        const val DEMO_NAME = "mobile_showcase"
        const val DEFAULT_FONT_SP = 13f
        const val MIN_FONT_SP = 7f
        const val MAX_FONT_SP = 32f
        private const val INITIAL_COLS = 48
        private const val INITIAL_ROWS = 24
        private const val STOP_GRACE_MS = 1500L
    }
}
