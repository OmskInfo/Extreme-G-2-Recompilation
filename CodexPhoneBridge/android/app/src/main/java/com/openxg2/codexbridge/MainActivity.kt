package com.openxg2.codexbridge

import android.content.res.ColorStateList
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.os.Build
import android.os.Bundle
import android.text.InputType
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.view.WindowInsets
import android.view.WindowManager
import android.view.inputmethod.EditorInfo
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.Space
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import java.util.concurrent.Executors
import kotlin.math.roundToInt

class MainActivity : AppCompatActivity() {
    private val client = BridgeClient()
    private val worker = Executors.newSingleThreadExecutor()
    private val preferences by lazy { getSharedPreferences("bridge", MODE_PRIVATE) }

    private lateinit var baseUrl: EditText
    private lateinit var pairCode: EditText
    private lateinit var taskId: EditText
    private lateinit var message: EditText
    private lateinit var rootScroll: ScrollView
    private lateinit var conversation: LinearLayout
    private lateinit var connectionDot: TextView
    private lateinit var connectionLabel: TextView
    private lateinit var taskStatusLabel: TextView
    private var hasConversation = false

    private val screen = Color.rgb(9, 13, 20)
    private val cardColor = Color.rgb(14, 22, 34)
    private val fieldColor = Color.rgb(17, 28, 43)
    private val lineColor = Color.rgb(39, 55, 75)
    private val primaryText = Color.rgb(235, 242, 249)
    private val secondaryText = Color.rgb(148, 164, 183)
    private val cyan = Color.rgb(107, 231, 225)
    private val violet = Color.rgb(173, 145, 255)
    private val amber = Color.rgb(255, 198, 92)
    private val coral = Color.rgb(255, 125, 125)
    private val taskStates = setOf("running", "waiting_for_input", "completed", "failed", "cancelled", "disconnected", "unknown")

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE)
        client.setToken(preferences.getString("token", null))
        setContentView(buildUi())
    }

    private fun buildUi(): View {
        rootScroll = ScrollView(this).apply {
            isFillViewport = true
            setBackgroundColor(screen)
            setOnApplyWindowInsetsListener { _, insets ->
                val keyboardHeight = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                    insets.getInsets(WindowInsets.Type.ime()).bottom
                } else {
                    insets.systemWindowInsetBottom
                }
                setPadding(0, 0, 0, keyboardHeight)
                if (keyboardHeight > 0) {
                    postDelayed({ fullScroll(View.FOCUS_DOWN) }, 80)
                }
                insets
            }
        }
        val content = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(18), dp(14), dp(18), dp(28))
        }
        rootScroll.addView(content, ViewGroup.LayoutParams(-1, -2))
        rootScroll.requestApplyInsets()

        content.addView(buildHeader())
        content.addView(sectionLabel("BRIDGE CONNECTION"))
        content.addView(buildConnectionCard())
        content.addView(sectionLabel("CURRENT TASK"))
        content.addView(buildTaskCard())
        content.addView(sectionLabel("CONVERSATION"))
        content.addView(buildConversationCard())
        content.addView(buildComposer())

        return rootScroll
    }

    private fun buildHeader(): View {
        val card = card()
        val titleRow = LinearLayout(this).apply { gravity = Gravity.CENTER_VERTICAL }
        titleRow.addView(text("CODEX PHONE BRIDGE", 20f, primaryText, Typeface.BOLD), weightParams())
        titleRow.addView(actionButton("Refresh", cyan) { pairAndLoad() }, wrapParams())
        card.addView(titleRow)
        card.addView(text("A quiet remote window into the work on your PC.", 13f, secondaryText).apply {
            setPadding(0, dp(4), 0, dp(12))
        })
        val stateRow = LinearLayout(this).apply { gravity = Gravity.CENTER_VERTICAL }
        connectionDot = text("\u2022", 18f, amber, Typeface.BOLD)
        connectionLabel = text("Not paired", 13f, amber, Typeface.BOLD)
        stateRow.addView(connectionDot, wrapParams())
        stateRow.addView(connectionLabel, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = dp(6) })
        stateRow.addView(text("Tailscale-ready", 11f, secondaryText), wrapParams())
        card.addView(stateRow)
        return card
    }

    private fun buildConnectionCard(): View {
        val card = card()
        baseUrl = inputField(
            "Bridge URL",
            preferences.getString("baseUrl", "https://your-machine.tailnet.ts.net")
                ?: "https://your-machine.tailnet.ts.net"
        )
        baseUrl.inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_URI
        pairCode = inputField("Six-digit pairing code")
        pairCode.inputType = InputType.TYPE_CLASS_NUMBER
        pairCode.imeOptions = EditorInfo.IME_ACTION_DONE
        card.addView(baseUrl, fieldParams())
        card.addView(pairCode, fieldParams())

        val actions = LinearLayout(this).apply { gravity = Gravity.CENTER_VERTICAL }
        actions.addView(actionButton("Pair / Refresh", cyan) { pairAndLoad() }, LinearLayout.LayoutParams(0, dp(46), 1f))
        actions.addView(Space(this), LinearLayout.LayoutParams(dp(10), 1))
        actions.addView(actionButton("Clear pairing", secondaryText) { clearPairing() }, LinearLayout.LayoutParams(0, dp(46), 1f))
        card.addView(actions)
        return card
    }

    private fun buildTaskCard(): View {
        val card = card()
        taskId = inputField("Task id")
        taskId.inputType = InputType.TYPE_CLASS_TEXT
        card.addView(taskId, fieldParams())
        val statusRow = LinearLayout(this).apply { gravity = Gravity.CENTER_VERTICAL }
        statusRow.addView(text("STATE", 11f, secondaryText, Typeface.BOLD), wrapParams())
        statusRow.addView(pill("Waiting for a task", violet).also { taskStatusLabel = it }, LinearLayout.LayoutParams(0, dp(32), 1f).apply { leftMargin = dp(10) })
        card.addView(statusRow)

        val commands = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        val firstRow = LinearLayout(this)
        firstRow.addView(commandButton("Continue", cyan, "CONTINUE"), commandParams())
        firstRow.addView(Space(this), LinearLayout.LayoutParams(dp(8), 1))
        firstRow.addView(commandButton("Status", violet, "STATUS"), commandParams())
        val secondRow = LinearLayout(this).apply { setPadding(0, dp(8), 0, 0) }
        secondRow.addView(commandButton("Stop", coral, "STOP"), commandParams())
        secondRow.addView(Space(this), LinearLayout.LayoutParams(dp(8), 1))
        secondRow.addView(commandButton("Approve", amber, "APPROVE"), commandParams())
        commands.addView(firstRow)
        commands.addView(secondRow)
        card.addView(commands)
        return card
    }

    private fun buildConversationCard(): View {
        val card = card()
        conversation = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(0, 0, 0, 0)
        }
        addIncomingBubble("BRIDGE", "No events yet. Pair with the bridge to start listening.", secondaryText)
        card.addView(conversation)
        return card
    }

    private fun buildComposer(): View {
        val card = card().apply { setPadding(dp(14), dp(14), dp(14), dp(12)) }
        message = EditText(this).apply {
            hint = "Reply to this task..."
            setHintTextColor(secondaryText)
            setTextColor(primaryText)
            textSize = 14f
            gravity = Gravity.TOP or Gravity.START
            minLines = 3
            maxLines = 7
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_MULTI_LINE or InputType.TYPE_TEXT_FLAG_CAP_SENTENCES
            imeOptions = EditorInfo.IME_FLAG_NO_EXTRACT_UI
            setPadding(dp(13), dp(12), dp(13), dp(12))
            background = rounded(fieldColor, lineColor, 12)
        }
        message.setOnFocusChangeListener { _, hasFocus ->
            if (hasFocus) {
                rootScroll.postDelayed({
                    rootScroll.smoothScrollTo(0, rootScroll.getChildAt(0).height)
                }, 180)
            }
        }
        card.addView(message, LinearLayout.LayoutParams(-1, -2))
        val send = actionButton("Send reply", cyan) { sendReply() }
        card.addView(send, LinearLayout.LayoutParams(-1, dp(46)).apply { topMargin = dp(10) })
        return card
    }

    private fun commandButton(label: String, color: Int, command: String): Button =
        actionButton(label, color) { runAction({ client.command(url(), task(), command) }) { addOutgoingBubble(command, it) } }

    private fun pairAndLoad() {
        setConnectionState("Connecting...", amber)
        runAction({
            preferences.edit().putString("baseUrl", url()).apply()
            val tasks = try {
                client.listTasks(url())
            } catch (error: BridgeHttpException) {
                if (error.statusCode != 401) throw error
                client.clearToken()
                preferences.edit().remove("token").apply()
                val code = pairCode.text.toString().trim()
                require(code.length == 6) { "Saved pairing expired. Enter the current six-digit pairing code from the bridge host." }
                val token = client.pair(url(), code)
                client.setToken(token)
                preferences.edit().putString("token", token).apply()
                client.listTasks(url())
            }
            tasks.firstOrNull()?.let { task ->
                runOnUiThread {
                    taskId.setText(task.id)
                    setTaskState(task.status)
                }
                client.history(url(), task.id).forEach(::showEvent)
                client.stream(url(), task.id, 0, ::showEvent)
            }
            "Loaded ${tasks.size} task(s)"
        }) {
            setConnectionState("Connected", cyan)
            addOutgoingBubble("BRIDGE", it)
        }
    }

    private fun sendReply() {
        val text = message.text.toString().trim()
        if (text.isEmpty()) return
        runAction({ client.sendMessage(url(), task(), text) }) {
            message.setText("")
            addOutgoingBubble("YOU", text)
            addIncomingBubble("BRIDGE", it, cyan)
        }
    }

    private fun clearPairing() {
        client.clearToken()
        preferences.edit().remove("token").apply()
        pairCode.setText("")
        setConnectionState("Not paired", amber)
        addIncomingBubble("BRIDGE", "Saved pairing cleared on this phone.", amber)
    }

    private fun runAction(action: () -> String, onSuccess: ((String) -> Unit)? = null) {
        worker.submit {
            try {
                val result = action()
                if (onSuccess != null) onSuccess(result) else showText(result)
            } catch (error: BridgeHttpException) {
                if (error.statusCode == 401) {
                    client.clearToken()
                    preferences.edit().remove("token").apply()
                    setConnectionState("Pairing expired", amber)
                    showText("Authorization expired. Enter the current six-digit pairing code and tap Pair / Refresh.")
                } else {
                    showText("Error: ${error.message}")
                }
            } catch (error: Throwable) {
                showText("Error: ${error.message}")
            }
        }
    }

    private fun showEvent(event: BridgeEvent) {
        if (event.type in taskStates) setTaskState(event.type)
        addIncomingBubble("${event.type}  #${event.sequence}", event.payload, violet)
    }

    private fun showText(text: String) = addIncomingBubble("BRIDGE", text, secondaryText)

    private fun addIncomingBubble(label: String, body: String, accent: Int) {
        runOnUiThread {
            removePlaceholderIfNeeded()
            conversation.addView(bubble(label, body, false, accent))
            scrollConversation()
        }
    }

    private fun addOutgoingBubble(label: String, body: String) {
        runOnUiThread {
            removePlaceholderIfNeeded()
            conversation.addView(bubble(label, body, true, cyan))
            scrollConversation()
        }
    }

    private fun removePlaceholderIfNeeded() {
        if (!hasConversation) {
            conversation.removeAllViews()
            hasConversation = true
        }
    }

    private fun scrollConversation() {
        conversation.post {
            (conversation.parent?.parent as? ScrollView)?.fullScroll(View.FOCUS_DOWN)
        }
    }

    private fun setConnectionState(label: String, color: Int) = runOnUiThread {
        connectionLabel.text = label
        connectionLabel.setTextColor(color)
        connectionDot.setTextColor(color)
    }

    private fun setTaskState(state: String) = runOnUiThread {
        taskStatusLabel.text = state.replace('_', ' ')
        taskStatusLabel.setTextColor(if (state == "failed" || state == "cancelled") coral else violet)
    }

    private fun bubble(label: String, body: String, outgoing: Boolean, accent: Int): View {
        val row = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = if (outgoing) Gravity.END else Gravity.START
            setPadding(0, dp(4), 0, dp(4))
        }
        if (!outgoing) row.addView(Space(this), LinearLayout.LayoutParams(dp(22), 1))
        val bodyColumn = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(13), dp(9), dp(13), dp(10))
            background = rounded(if (outgoing) Color.rgb(21, 71, 78) else Color.rgb(20, 30, 44), accent, 18)
        }
        bodyColumn.addView(text(label, 10f, accent, Typeface.BOLD))
        bodyColumn.addView(text(body.ifBlank { " " }, 14f, primaryText).apply { setPadding(0, dp(4), 0, 0) })
        val maxWidth = (resources.displayMetrics.widthPixels - dp(70)).coerceAtMost(dp(330))
        row.addView(bodyColumn, LinearLayout.LayoutParams(maxWidth, -2))
        if (outgoing) row.addView(Space(this), LinearLayout.LayoutParams(dp(22), 1))
        return row
    }

    private fun sectionLabel(value: String): View = text(value, 11f, secondaryText, Typeface.BOLD).apply {
        setPadding(dp(2), dp(18), dp(2), dp(7))
    }

    private fun card(): LinearLayout = LinearLayout(this).apply {
        orientation = LinearLayout.VERTICAL
        setPadding(dp(14), dp(14), dp(14), dp(14))
        background = rounded(cardColor, lineColor, 14)
        layoutParams = LinearLayout.LayoutParams(-1, -2).apply { bottomMargin = dp(3) }
    }

    private fun pill(value: String, color: Int): TextView = text(value, 12f, color, Typeface.BOLD).apply {
        gravity = Gravity.CENTER
        background = rounded(Color.TRANSPARENT, color, 16)
    }

    private fun inputField(hint: String, value: String = ""): EditText = EditText(this).apply {
        this.hint = hint
        setText(value)
        setHintTextColor(secondaryText)
        setTextColor(primaryText)
        textSize = 14f
        setSingleLine(true)
        setPadding(dp(13), 0, dp(13), 0)
        background = rounded(fieldColor, lineColor, 12)
    }

    private fun actionButton(label: String, color: Int, action: () -> Unit): Button = Button(this).apply {
        text = label
        textSize = 12f
        isAllCaps = false
        setTextColor(if (color == secondaryText) primaryText else screen)
        typeface = Typeface.create(Typeface.DEFAULT, Typeface.BOLD)
        minHeight = dp(44)
        minimumHeight = dp(44)
        stateListAnimator = null
        backgroundTintList = ColorStateList.valueOf(color)
        setOnClickListener { action() }
    }

    private fun text(value: String, size: Float, color: Int, style: Int = Typeface.NORMAL): TextView = TextView(this).apply {
        text = value
        textSize = size
        setTextColor(color)
        typeface = Typeface.create(Typeface.DEFAULT, style)
    }

    private fun rounded(fill: Int, stroke: Int, radius: Int): GradientDrawable = GradientDrawable().apply {
        setColor(fill)
        cornerRadius = dp(radius).toFloat()
        setStroke(dp(1), stroke)
    }

    private fun fieldParams() = LinearLayout.LayoutParams(-1, dp(50)).apply { bottomMargin = dp(10) }
    private fun commandParams() = LinearLayout.LayoutParams(0, dp(44), 1f)
    private fun wrapParams() = LinearLayout.LayoutParams(-2, -2)
    private fun weightParams() = LinearLayout.LayoutParams(0, -2, 1f)
    private fun dp(value: Int): Int = (value * resources.displayMetrics.density).roundToInt()
    private fun url() = baseUrl.text.toString().trim()
    private fun task() = taskId.text.toString().trim()
}
