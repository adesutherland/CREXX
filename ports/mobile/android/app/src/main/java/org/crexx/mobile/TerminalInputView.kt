// cREXX License (MIT)
package org.crexx.mobile

import android.content.Context
import android.text.InputType
import android.view.KeyEvent
import android.view.View
import android.view.inputmethod.BaseInputConnection
import android.view.inputmethod.EditorInfo
import android.view.inputmethod.InputConnection
import android.view.inputmethod.InputMethodManager
import androidx.core.view.ViewCompat
import androidx.core.view.WindowInsetsCompat

/**
 * Invisible focus target for the soft keyboard. Committed text goes to
 * [onText]; Backspace/Enter arrive either as key events (routed by
 * MainActivity.dispatchKeyEvent) or as IME editing calls translated here.
 * Suggestions/composition are disabled so each keystroke commits directly.
 */
class TerminalInputView(context: Context) : View(context) {

    var onText: (String) -> Unit = {}
    var onKey: (String) -> Unit = {}

    init {
        isFocusable = true
        isFocusableInTouchMode = true
    }

    override fun onCheckIsTextEditor(): Boolean = true

    override fun onCreateInputConnection(outAttrs: EditorInfo): InputConnection {
        outAttrs.inputType = InputType.TYPE_CLASS_TEXT or
            InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD or
            InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
        outAttrs.imeOptions = EditorInfo.IME_FLAG_NO_EXTRACT_UI or
            EditorInfo.IME_FLAG_NO_FULLSCREEN or EditorInfo.IME_ACTION_NONE
        outAttrs.initialSelStart = 0
        outAttrs.initialSelEnd = 0
        return TerminalInputConnection()
    }

    fun showKeyboard() {
        requestFocus()
        val imm = context.getSystemService(Context.INPUT_METHOD_SERVICE) as InputMethodManager
        imm.showSoftInput(this, InputMethodManager.SHOW_IMPLICIT)
    }

    fun toggleKeyboard() {
        val imm = context.getSystemService(Context.INPUT_METHOD_SERVICE) as InputMethodManager
        val visible = ViewCompat.getRootWindowInsets(this)?.isVisible(WindowInsetsCompat.Type.ime()) ?: false
        if (visible) imm.hideSoftInputFromWindow(windowToken, 0) else showKeyboard()
    }

    private inner class TerminalInputConnection : BaseInputConnection(this@TerminalInputView, false) {
        private var composing = StringBuilder()

        override fun commitText(text: CharSequence?, newCursorPosition: Int): Boolean {
            composing.setLength(0)
            deliver(text?.toString().orEmpty())
            return true
        }

        override fun setComposingText(text: CharSequence?, newCursorPosition: Int): Boolean {
            // Composition is disabled via input type, but some IMEs compose
            // anyway: hold the text and deliver it when composition ends.
            composing.setLength(0)
            composing.append(text ?: "")
            return true
        }

        override fun finishComposingText(): Boolean {
            if (composing.isNotEmpty()) {
                val text = composing.toString()
                composing.setLength(0)
                deliver(text)
            }
            return true
        }

        override fun deleteSurroundingText(beforeLength: Int, afterLength: Int): Boolean {
            if (composing.isNotEmpty()) {
                composing.setLength(maxOf(0, composing.length - beforeLength))
                return true
            }
            repeat(beforeLength.coerceIn(0, 64)) { onKey("Backspace") }
            repeat(afterLength.coerceIn(0, 64)) { onKey("Delete") }
            return true
        }

        override fun performEditorAction(actionCode: Int): Boolean {
            onKey("Enter")
            return true
        }

        override fun sendKeyEvent(event: KeyEvent): Boolean {
            // Routed through the window to MainActivity.dispatchKeyEvent.
            return super.sendKeyEvent(event)
        }

        private fun deliver(text: String) {
            if (text.isEmpty()) return
            // Split on newlines so soft-keyboard Enter becomes a key press.
            val parts = text.split('\n')
            parts.forEachIndexed { index, part ->
                if (part.isNotEmpty()) onText(part)
                if (index < parts.size - 1) onKey("Enter")
            }
        }
    }
}
