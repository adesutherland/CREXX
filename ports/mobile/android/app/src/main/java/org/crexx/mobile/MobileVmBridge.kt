// cREXX License (MIT)
package org.crexx.mobile

/**
 * Kotlin wrapper over the JNI bridge (crexx_mobile_jni.c) to the shared mobile
 * host. One instance owns one native host and its dedicated VM thread.
 *
 * Threading: every method is safe to call from the UI thread. The VM runs on
 * the host's own thread and never calls into Java; the UI polls [generation]
 * every frame and calls [snapshot] when it changes.
 *
 * Lifecycle: IDLE -> (add modules) -> [start] -> RUNNING -> FINISHED/FAILED
 * -> [reset] -> IDLE. Call [close] exactly once when finished.
 */
class MobileVmBridge(cols: Int, rows: Int) : AutoCloseable {

    private var handle: Long = nativeCreate(cols.coerceAtLeast(1), rows.coerceAtLeast(1))

    init {
        check(handle != 0L) { "crexx_mobile_host_create failed" }
    }

    private fun h(): Long {
        check(handle != 0L) { "MobileVmBridge is closed" }
        return handle
    }

    val isClosed: Boolean get() = handle == 0L

    /** Adds the showcase RXBIN embedded in the native library. */
    fun addDemo(): Boolean = nativeAddDemo(h()) == 0

    /** Adds an RXBIN 008 image (copied natively). Only valid while IDLE. */
    fun addModule(bytes: ByteArray): Boolean = nativeAddModule(h(), bytes) == 0

    /** Starts the VM thread; [args] are argv as REXX sees it (argv[0] = name). */
    fun start(args: Array<String>): Boolean = nativeStart(h(), args) == 0

    val state: Int get() = nativeState(h())
    val exitCode: Int get() = nativeExitCode(h())
    val error: String get() = nativeError(h())

    /** Returns to IDLE after FINISHED/FAILED; false while running. */
    fun reset(): Boolean = nativeReset(h()) == 0

    fun sendKey(name: String, modifiers: Int = 0) = nativeSendKey(h(), name, modifiers)
    fun sendText(text: String) { if (text.isNotEmpty()) nativeSendText(h(), text) }
    fun sendPaste(text: String) = nativeSendPaste(h(), text)
    fun sendTap(col: Int, row: Int) = nativeSendTap(h(), col, row)
    fun sendWheel(col: Int, row: Int, dx: Int, dy: Int) = nativeSendWheel(h(), col, row, dx, dy)
    fun resize(cols: Int, rows: Int) = nativeResize(h(), cols, rows)
    fun interrupt() = nativeInterrupt(h())
    fun scrollView(delta: Int): Int = nativeScrollView(h(), delta)

    val generation: Long get() = nativeGeneration(h())
    val consoleOpen: Boolean get() = nativeConsoleOpen(h())

    /** OSC title captured by the most recent [snapshot]. */
    val title: String get() = nativeTitle(h())

    /**
     * Copies visible cells (4 ints each: codepoint, fg RGBA, bg RGBA, attrs)
     * into [cells] and the terminal info into [info] (length >= [INFO_LENGTH]).
     * Returns the cell count, or -1 when [cells] is too small; [info] is
     * always filled, so callers can grow to cols*rows*4 and retry.
     */
    fun snapshot(cells: IntArray?, info: IntArray): Int = nativeSnapshot(h(), cells, info)

    /** Stops the VM (waiting up to [timeoutMs]) and frees the native host. */
    override fun close() {
        close(2000)
    }

    fun close(timeoutMs: Int) {
        val current = handle
        if (current != 0L) {
            handle = 0L
            nativeDestroy(current, timeoutMs)
        }
    }

    companion object {
        const val STATE_IDLE = 0
        const val STATE_RUNNING = 1
        const val STATE_FINISHED = 2
        const val STATE_FAILED = 3

        const val MOD_SHIFT = 1
        const val MOD_ALT = 2
        const val MOD_CTRL = 4

        // Cell attribute bits (crexx_ansi_term.h).
        const val ATTR_BOLD = 0x0001
        const val ATTR_DIM = 0x0002
        const val ATTR_ITALIC = 0x0004
        const val ATTR_UNDERLINE = 0x0008
        const val ATTR_INVERSE = 0x0010
        const val ATTR_STRIKE = 0x0020
        const val ATTR_BLINK = 0x0040
        const val ATTR_HIDDEN = 0x0080
        const val ATTR_WIDE = 0x0100
        const val ATTR_WIDE_TRAILER = 0x0200

        // Info array indices (crexx_mobile_jni.c).
        const val INFO_COLS = 0
        const val INFO_ROWS = 1
        const val INFO_CURSOR_COL = 2
        const val INFO_CURSOR_ROW = 3
        const val INFO_CURSOR_VISIBLE = 4
        const val INFO_ALT_SCREEN = 5
        const val INFO_SCROLLBACK = 6
        const val INFO_VIEW_OFFSET = 7
        const val INFO_DEFAULT_FG = 8
        const val INFO_DEFAULT_BG = 9
        const val INFO_BELL_COUNT = 10
        const val INFO_MOUSE_MODES = 11
        const val INFO_GENERATION_LO = 12
        const val INFO_GENERATION_HI = 13
        const val INFO_LENGTH = 14

        fun stateName(state: Int): String = when (state) {
            STATE_IDLE -> "idle"
            STATE_RUNNING -> "running"
            STATE_FINISHED -> "finished"
            STATE_FAILED -> "failed"
            else -> "?"
        }

        /** cREXX version + "rxlean mobile". */
        val version: String get() = nativeVersion()

        init {
            System.loadLibrary("crexxmobile")
        }

        @JvmStatic private external fun nativeCreate(cols: Int, rows: Int): Long
        @JvmStatic private external fun nativeDestroy(h: Long, timeoutMs: Int): Int
        @JvmStatic private external fun nativeAddDemo(h: Long): Int
        @JvmStatic private external fun nativeAddModule(h: Long, bytes: ByteArray): Int
        @JvmStatic private external fun nativeStart(h: Long, args: Array<String>): Int
        @JvmStatic private external fun nativeState(h: Long): Int
        @JvmStatic private external fun nativeExitCode(h: Long): Int
        @JvmStatic private external fun nativeError(h: Long): String
        @JvmStatic private external fun nativeReset(h: Long): Int
        @JvmStatic private external fun nativeSendKey(h: Long, name: String, mods: Int)
        @JvmStatic private external fun nativeSendText(h: Long, text: String)
        @JvmStatic private external fun nativeSendPaste(h: Long, text: String)
        @JvmStatic private external fun nativeSendTap(h: Long, col: Int, row: Int)
        @JvmStatic private external fun nativeSendWheel(h: Long, col: Int, row: Int, dx: Int, dy: Int)
        @JvmStatic private external fun nativeResize(h: Long, cols: Int, rows: Int)
        @JvmStatic private external fun nativeInterrupt(h: Long)
        @JvmStatic private external fun nativeGeneration(h: Long): Long
        @JvmStatic private external fun nativeScrollView(h: Long, delta: Int): Int
        @JvmStatic private external fun nativeConsoleOpen(h: Long): Boolean
        @JvmStatic private external fun nativeSnapshot(h: Long, cells: IntArray?, info: IntArray): Int
        @JvmStatic private external fun nativeTitle(h: Long): String
        @JvmStatic private external fun nativeVersion(): String
    }
}
